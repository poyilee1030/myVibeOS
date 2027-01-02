/* =============================================================================
 * file.c — open / read / close 的實作（Step 19）
 * =============================================================================
 *
 * 【三層】  使用者：fd（小整數）
 *           kernel：process->files[fd] → struct file（位移）→ struct fat_file（檔案本身）
 *           磁碟：  fat_read 照 cluster 鏈讀
 *  同一個檔案開兩次是兩個 struct file，各有各的位移，互不影響。
 *
 * 【資料怎麼到使用者手上】fat_read 讀進 kernel 的緩衝區，再 copy_to_user（Step 18）。
 *  不讓 fat_read 直接寫使用者的位址：那等於把使用者的指標交給一個不知道它是使用者指標的函式。
 *
 * 【資源跟著行程走】struct file 從 heap 拿。行程 exit、被殺、或忘了 close，task.c 都會呼叫
 *  file_close_all 把它們還回去，不然 heap 會被結束的行程一點一點吃掉。
 * ========================================================================== */

#include "file.h"
#include "process.h"
#include "task.h"
#include "heap.h"
#include "uaccess.h"
#include "syscall_nr.h"
#include "console.h"
#include "pipe.h"
#include "pty.h"
#include "socket.h"
#include "screen.h"
#include "shm.h"
#include "input.h"
#include "keyboard.h"
#include "paging.h"
#include "vm.h"
#include "io.h"
#include "lock.h"

#define READ_CHUNK 512                 /* kernel 端的緩衝區：一次最多讀這麼多，再 copy_to_user */

/* 拿 fd 對應的開檔物件；fd 超出範圍或沒開 → 0（呼叫者回 -EBADF）。
 * fd 是使用者給的任何整數：先檢查範圍再當索引，負數也擋（轉成 uint32_t 就很大）。 */
static struct file *lookup(struct task *t, int fd) {
    if ((uint32_t)fd >= TASK_MAX_FILES) {
        return 0;
    }
    return t->proc->files[fd];
}

/* 同上，而且自己拿一份參考（Step 49）：會睡的 system call 都用這個，用完 file_put。
 *  睡著的時候別條執行緒可能把這個 fd 關掉：fd 表裡沒有了，開檔物件要等我們做完才真的關 */
static struct file *grab(struct task *t, int fd) {
    uint32_t irq = irq_save();
    spin_lock(&t->proc->files_lock);   /* Step 50：看到它、還沒算進自己的時候，別條在別顆上把它關掉，就是已經還掉的記憶體了 */
    struct file *f = lookup(t, fd);
    race_window();
    if (f) file_hold(f);
    spin_unlock(&t->proc->files_lock);
    irq_restore(irq);
    return f;
}

/* 剛建好的開檔物件放進最小的空號。建的時候可能睡過，之前看到的空號可能被別條用掉了，所以現在才找（Step 49）*/
static int install(struct task *t, struct file *f);

static int is_pipe(const struct file *f) {
    return f && (f->kind == FILE_PIPE_READ || f->kind == FILE_PIPE_WRITE);
}

/* 只是先猜一下要不要大鎖，沒有拿 files_lock：別條可能正在換這個 fd。猜錯了 right_lock 會補上（Step 50）*/
int file_is_pipe(struct task *t, int fd) {
    return is_pipe(lookup(t, fd));
}

/* 真的拿到手的不是 pipe，就一定要有大鎖 */
static void right_lock(const struct file *f) {
    if (!is_pipe(f)) {
        uint32_t irq = irq_save();
        klock_need();
        irq_restore(irq);
    }
}

/* 開著的檔案（所有行程加起來）串成一串。兩件事要問它：
 *   有沒有人開著（Step 23）：開著的檔案不准刪、不准清空。每個開檔物件有自己那一份 struct fat_file，
 *                            刪掉之後它還指著已經還回去的 cluster
 *   有沒有人在執行（Step 35）：text 是跑到才讀進來的，這時改檔案等於改執行中的程式，所以不准寫
 * Step 38 之前是一個陣列，拿「根目錄的第幾項」當索引；有了子目錄，第 3 項不只一個，要連是哪個目錄一起比。
 * 開著的檔案擋住了 rmdir（目錄不是空的），所以 dir 這個 cluster 不會被還回去、又變成別的目錄 */
static struct file *open_files;

enum use { OPEN, RUNNING };
static int in_use(const struct fat_file *ff, enum use how) {
    int yes = 0;
    uint32_t irq = irq_save();         /* file_put 不拿 fat_lock：走到一半不能有人從這一串裡拿掉 */
    for (struct file *f = open_files; f && !yes; f = f->next_open) {
        yes = f->f.dir == ff->dir && f->f.entry == ff->entry && (how == OPEN || f->running);
    }
    irq_restore(irq);
    return yes;
}

/* 主控台：大家共用這一個，從不釋放（refs 從 1 起，那一個是 kernel 自己的）*/
static struct file console = { .kind = FILE_CONSOLE, .refs = 1 };

void file_init(struct process *p) {
    for (int fd = 0; fd <= 2; fd++) {
        p->files[fd] = &console;
        console.refs++;
    }
}

/* from 起最小的空號；沒有回 -1 */
static int free_fd(const struct task *t, int from) {
    for (int fd = from; fd < (int)TASK_MAX_FILES; fd++) {
        if (!t->proc->files[fd]) return fd;
    }
    return -1;
}

static int install(struct task *t, struct file *f) {
    int fd = free_fd(t, 0);
    if (fd < 0) {
        file_put(f);
        return -EMFILE;
    }
    t->proc->files[fd] = f;
    return fd;
}

struct file *file_new(const char *name, uint32_t flags, int *result) {
    struct fat_file ff;
    int err = 0;
    struct file *f = kmalloc(sizeof *f);   /* 先配好記憶體：不要先建檔（或清空檔案）才失敗 */
    if (!f) {
        *result = -ENOMEM;
        return 0;
    }
    uint16_t cwd = task_current()->proc->cwd;
    mutex_lock(&fat_lock);             /* Step 25：到掛進 open_files 為止是同一件事：中間不能有別人來刪這個檔 */
    int found = fat_open(cwd, name, &ff), there = found == 0;
    if (flags & ~(uint32_t)(O_CREATE | O_TRUNC | O_APPEND)) {
        err = -EINVAL;
    } else if (!there && (found != -ENOENT || !(flags & O_CREATE))) {
        err = found;                   /* 沒有、或讀不出目錄（-EIO：說不定有這個檔，不能去建一個、順便把它清空）*/
    } else if (there && (ff.attr & FAT_ATTR_DIR)) {
        err = -EISDIR;                 /* 目錄的內容只能由 fat.c 改；要看裡面有什麼用 readdir */
    } else if (there && (flags & O_TRUNC) && in_use(&ff, OPEN)) {
        err = -EBUSY;                  /* 別的 fd 開著它：清空會讓那個 fd 指著還回去的 cluster */
    } else if (!there || (flags & O_TRUNC)) {
        err = fat_create(cwd, name, &ff);      /* 沒有就建，有就清空 */
    }
    if (!err) {
        f->f = ff;
        f->running = 0;
        uint32_t irq = irq_save();
        f->next_open = open_files;
        open_files = f;
        irq_restore(irq);
    }
    mutex_unlock(&fat_lock);
    *result = err;
    if (err) {
        kfree(f);
        return 0;
    }
    f->kind = FILE_FAT;
    f->off = 0;
    f->refs = 1;
    f->pos = (struct mutex){ .owner = 0 };
    f->pipe = 0;
    f->append = (flags & O_APPEND) != 0;
    return f;
}

void file_run(struct file *f) {
    f->running = 1;
}

int file_open(struct task *t, const char *name, uint32_t flags) {
    int err, fd = free_fd(t, 0);
    if (fd < 0) {
        return -EMFILE;                /* 先看有沒有空號，理由同上 */
    }
    struct file *f = file_new(name, flags, &err);
    return f ? install(t, f) : err;
}

int file_unlink(const char *name) {
    uint16_t cwd = task_current()->proc->cwd;
    struct fat_file ff;
    mutex_lock(&fat_lock);
    int r = fat_open(cwd, name, &ff);
    if (r == 0) r = in_use(&ff, OPEN) ? -EBUSY : fat_unlink(cwd, name);
    mutex_unlock(&fat_lock);
    return r;
}

/* Step 57：開著的檔案是用「哪個目錄的第幾項」認的，換掉之後那一項是別人的內容，所以兩邊都不能有人開著 */
int file_rename(const char *from, const char *to) {
    uint16_t cwd = task_current()->proc->cwd;
    struct fat_file a, b;
    mutex_lock(&fat_lock);
    int r = fat_open(cwd, from, &a);
    if (r == 0) r = in_use(&a, OPEN) || (fat_open(cwd, to, &b) == 0 && in_use(&b, OPEN)) ? -EBUSY : fat_rename(cwd, from, to);
    mutex_unlock(&fat_lock);
    return r;
}

/* ---------------------------------------------------------------- 目錄（Step 38）
 *  目前的目錄記在行程裡（process->cwd，第一個 cluster）。有人在裡面的目錄不能刪：那個 cluster 還回去之後
 *  會變成別人的，他卻還照著它找檔案。看有沒有人、刪掉，和 chdir 都拿著 fat_lock，中間不會有人走進去 */
int file_mkdir(const char *path) {
    mutex_lock(&fat_lock);
    int r = fat_mkdir(task_current()->proc->cwd, path);
    mutex_unlock(&fat_lock);
    return r;
}

int file_rmdir(const char *path) {
    uint16_t cwd = task_current()->proc->cwd;
    struct fat_file d;
    mutex_lock(&fat_lock);
    int r = fat_open(cwd, path, &d);
    if (r == 0) r = (d.attr & FAT_ATTR_DIR) && task_in_dir(d.cluster) ? -EBUSY : fat_rmdir(cwd, path);
    mutex_unlock(&fat_lock);
    return r;
}

int file_chdir(const char *path) {
    struct task *t = task_current();
    struct fat_file d;
    mutex_lock(&fat_lock);
    int r = fat_open(t->proc->cwd, path, &d);
    if (r == 0 && !(d.attr & FAT_ATTR_DIR)) r = -ENOTDIR;
    if (r == 0) t->proc->cwd = d.cluster;
    mutex_unlock(&fat_lock);
    return r;
}

int file_getcwd(char *buf, uint32_t max) {
    mutex_lock(&fat_lock);
    int r = fat_path(task_current()->proc->cwd, buf, max);
    mutex_unlock(&fat_lock);
    return r;
}

int file_readdir(const char *path, uint32_t index, struct fat_file *f) {
    struct fat_file d;
    mutex_lock(&fat_lock);
    int r = fat_open(task_current()->proc->cwd, path, &d);
    if (r == 0) r = d.attr & FAT_ATTR_DIR ? fat_dir(d.cluster, index, f) : -ENOTDIR;
    mutex_unlock(&fat_lock);
    return r;
}

/* 【兩把鎖，各管一件事】（Step 35）
 *    f->pos    一次 read / write 從頭到尾拿著：位移只有一個，兩個行程共用這個 fd 時不會插隊。
 *              不同的 fd 之間不保證：別人可以在兩段之間寫同一個檔案（Linux 的 ext4 也是這樣）。
 *    fat_lock  只在「硬碟 ↔ kernel 的緩衝區」那一小段拿著，碰使用者的記憶體時一定已經放掉。
 *  使用者的緩衝區可能是一頁還沒讀進來的檔案（mmap）：抄過去的時候會 #PF、去讀硬碟、去拿 fat_lock。
 *  那時自己還拿著它的話，就是自己等自己。
 *  Step 37 再加一把 append_lock：O_APPEND 的一次 write 從頭到尾拿著（全部的檔案共用一把，夠用了）。
 *  不然超過 512 bytes 的一次 write 在兩段之間會夾進別人接的東西。順序：pos → append_lock → load_lock → fat_lock。
 *  do_read、do_write 中途返回的地方很多，pos 放在外面一層拿、一層放，不會漏放。 */
int file_read_at(struct file *f, uint32_t off, void *buf, uint32_t len) {
    mutex_lock(&fat_lock);
    int n = fat_read(&f->f, off, buf, len);
    mutex_unlock(&fat_lock);
    return n;
}

/* Step 23：別的 fd 可能寫過：大小與第一個 cluster 以目錄項為準 */
static int refresh(struct file *f) {
    mutex_lock(&fat_lock);
    int e = fat_refresh(&f->f);
    mutex_unlock(&fat_lock);
    return e;
}

int file_to_map(struct task *t, int fd, struct file **f, uint32_t *size) {
    *f = grab(t, fd);
    if (!*f) {
        return -EBADF;
    }
    if ((*f)->kind == FILE_SCREEN) {
        *size = screen_bytes();
        return 0;
    }
    if ((*f)->kind == FILE_SHM) {
        *size = (*f)->shm->size;
        return 0;
    }
    int e = (*f)->kind != FILE_FAT ? -EINVAL : refresh(*f) != 0 ? -EIO : 0;   /* pipe、socket、主控台沒有「第幾個 byte」 */
    if (e) {
        file_put(*f);
        return e;
    }
    *size = (*f)->f.size;
    return 0;
}

static struct mutex append_lock;

static int do_read(struct file *f, uint32_t ubuf, uint32_t len) {
    uint8_t buf[READ_CHUNK];           /* kernel 堆疊上（每個 task 4 KB，夠用）*/
    if (copy_to_user(ubuf, "", 0) != 0) {
        return -EFAULT;                /* 長度 0、或已經在檔尾，也要求指標本身合理（和 write 一樣）*/
    }
    uint32_t done = 0;
    while (done < len) {
        uint32_t n = len - done < READ_CHUNK ? len - done : READ_CHUNK;
        refresh(f);
        int got = file_read_at(f, f->off, buf, n);
        if (got < 0) {
            return done ? (int)done : -EIO;      /* FAT 壞了：之前讀到的先交出去 */
        }
        if (got == 0) {
            break;                     /* 檔尾 */
        }
        if (copy_to_user(ubuf + done, buf, (uint32_t)got) != 0) {
            return done ? (int)done : -EFAULT;   /* 位移只推進已經交出去的部分 */
        }
        f->off += (uint32_t)got;
        done += (uint32_t)got;
    }
    return (int)done;
}

/* Step 23：寫檔案。一段一段抄進 kernel（copy_from_user），從目前的位移寫下去、推進位移 */
static int do_write(struct file *f, uint32_t ubuf, uint32_t len) {
    uint8_t buf[READ_CHUNK];
    if (copy_from_user(buf, ubuf, 0) != 0) {
        return -EFAULT;
    }
    uint32_t done = 0;
    while (done < len) {
        uint32_t n = len - done < READ_CHUNK ? len - done : READ_CHUNK;
        if (copy_from_user(buf, ubuf + done, n) != 0) {
            return done ? (int)done : -EFAULT;
        }
        if (in_use(&f->f, RUNNING)) {
            return done ? (int)done : -EBUSY;    /* Linux 是 ETXTBSY */
        }
        mutex_lock(&fat_lock);
        int fresh = fat_refresh(&f->f);
        if (f->append) {
            f->off = f->f.size;        /* Step 37：看檔尾在哪裡、寫下去，中間不能放掉鎖，不然兩個人會看到同一個檔尾 */
        }
        int put = fresh == 0 ? fat_write(&f->f, f->off, buf, n) : -1;
        int full = put != (int)n && fat_free_clusters() == 0;   /* 要在放掉鎖之前看：別人可能剛好刪掉一個檔 */
        mutex_unlock(&fat_lock);
        if (fresh != 0) {
            return done ? (int)done : -EIO;
        }
        if (put > 0) {
            f->off += (uint32_t)put;
            done += (uint32_t)put;
        }
        if (put != (int)n) {           /* 磁碟滿了或寫失敗：已經寫的先算數 */
            if (done) {
                return (int)done;
            }
            return full ? -ENOSPC : -EIO;
        }
    }
    return (int)done;
}

/* Step 53：圖形模式的輸入。至少等到一件，之後有幾件拿幾件。和 console_read 一樣，先確定放得下才從佇列拿 */
static int read_events(uint32_t ubuf, uint32_t len) {
    struct event e[16];
    uint32_t most = len / sizeof e[0], n = 0;
    if (most == 0) {
        return -EINVAL;
    }
    if (most > 16) {
        most = 16;
    }
    for (;;) {
        if (user_pages_in(ubuf, most * sizeof e[0], 1) != 0) {
            return -EFAULT;
        }
        while (n < most && input_take(&e[n])) n++;
        if (n) {
            return copy_to_user(ubuf, e, n * sizeof e[0]) == 0 ? (int)(n * sizeof e[0]) : -EFAULT;
        }
        if (input_wait() != 0) {
            return -EINTR;
        }
    }
}

static int read_from(struct file *f, uint32_t ubuf, uint32_t len) {
    switch (f->kind) {                  /* Step 32：每一種自己一條路，不再把「不是檔案」都當成 pipe */
    case FILE_CONSOLE:    return console_read(ubuf, len);
    case FILE_PIPE_READ:  return pipe_read(f->pipe, ubuf, len);
    case FILE_PIPE_WRITE: return -EBADF;                       /* 寫端不能讀 */
    case FILE_SOCKET:     return sock_read(f->sock, ubuf, len);
    case FILE_SCREEN:     return read_events(ubuf, len);       /* 像素用 mmap 拿 */
    case FILE_SHM:        return -EINVAL;                      /* 只能 mmap */
    case FILE_PTY_MASTER:
    case FILE_PTY_SLAVE:  return pty_read(f->pty, f->kind == FILE_PTY_MASTER, ubuf, len);
    case FILE_FAT:        break;
    }
    mutex_lock(&f->pos);
    int r = do_read(f, ubuf, len);
    mutex_unlock(&f->pos);
    return r;
}

static int write_to(struct file *f, uint32_t ubuf, uint32_t len) {
    switch (f->kind) {
    case FILE_CONSOLE:    return console_write(ubuf, len);
    case FILE_PIPE_READ:  return -EBADF;                       /* 讀端不能寫 */
    case FILE_PIPE_WRITE: return pipe_write(f->pipe, ubuf, len);
    case FILE_SOCKET:     return sock_write(f->sock, ubuf, len);
    case FILE_SCREEN:
    case FILE_SHM:        return -EINVAL;
    case FILE_PTY_MASTER:
    case FILE_PTY_SLAVE:  return pty_write(f->pty, f->kind == FILE_PTY_MASTER, ubuf, len);
    case FILE_FAT:        break;
    }
    mutex_lock(&f->pos);
    if (f->append) mutex_lock(&append_lock);
    int r = do_write(f, ubuf, len);
    if (f->append) mutex_unlock(&append_lock);
    mutex_unlock(&f->pos);
    return r;
}

int file_read(struct task *t, int fd, uint32_t ubuf, uint32_t len) {
    struct file *f = grab(t, fd);
    if (!f) {
        return -EBADF;
    }
    right_lock(f);
    int r = read_from(f, ubuf, len);
    file_put(f);
    return r;
}

int file_write(struct task *t, int fd, uint32_t ubuf, uint32_t len) {
    struct file *f = grab(t, fd);
    if (!f) {
        return -EBADF;
    }
    right_lock(f);
    int r = write_to(f, ubuf, len);
    file_put(f);
    return r;
}

/* lseek（Step 37）：只改 off 這個數字，不碰檔案。大小要問目錄項：別的 fd 可能剛把它寫長了。
 *  超過檔尾不行：fat_write 不能在檔尾之後留一個洞（Linux 可以，洞讀起來是 0）*/
int file_lseek(struct task *t, int fd, int32_t off, uint32_t whence) {
    struct file *f = grab(t, fd);
    if (!f) {
        return -EBADF;
    }
    if (f->kind != FILE_FAT || whence > SEEK_END) {
        int e = f->kind != FILE_FAT ? -ESPIPE : -EINVAL;
        file_put(f);
        return e;
    }
    mutex_lock(&f->pos);               /* 別人正在用這個 fd 讀寫的話，等他推完位移 */
    int r = refresh(f) != 0 ? -EIO : -EINVAL;
    uint32_t size = f->f.size, from = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? f->off : size;
    /* 不先加起來再比：off 是使用者給的，加起來可能繞回去 */
    if (r == -EINVAL && from <= size && (off < 0 ? 0u - (uint32_t)off <= from : (uint32_t)off <= size - from)) {
        f->off = from + (uint32_t)off;
        r = (int)f->off;
    }
    mutex_unlock(&f->pos);
    file_put(f);
    return r;
}

/* 把 fd 那一格換成 now，回傳原來的 */
static struct file *swap_fd(struct task *t, int fd, struct file *now) {
    uint32_t irq = irq_save();
    spin_lock(&t->proc->files_lock);
    struct file *was = lookup(t, fd);
    if ((uint32_t)fd < TASK_MAX_FILES) t->proc->files[fd] = now;
    spin_unlock(&t->proc->files_lock);
    irq_restore(irq);
    return was;
}

/* 不拿 fat_lock：不碰 FAT 的緩衝區，而且 reap 會在 schedule 裡呼叫它（那裡不能睡）*/
int file_close(struct task *t, int fd) {
    struct file *f = swap_fd(t, fd, 0);   /* 先拿掉、再釋放：表裡不留指向已釋放記憶體的指標 */
    if (!f) {
        return -EBADF;                 /* 沒開、或關過了：不能 kfree 第二次 */
    }
    file_put(f);
    return 0;
}

/* Step 49：讀寫 pipe 的路不拿大鎖，兩個行程可以同時在兩顆上加減同一個 refs，所以用 lock 前綴的指令：讀、改、寫一次做完 */
void file_hold(struct file *f) {
    __asm__ volatile ("lock incl %0" : "+m"(f->refs));
}

void file_put(struct file *f) {
    uint8_t last;
    __asm__ volatile ("lock decl %0; sete %1" : "+m"(f->refs), "=q"(last));
    if (!last) {
        return;                        /* Step 26：別的行程的 fd、或一段映射（Step 35）還在用它 */
    }
    uint32_t irq = irq_save();
    klock_need();                      /* 真的要關了：heap、socket 都是大鎖保護的。從讀寫 pipe 的路進來的，手上還沒有 */
    irq_restore(irq);
    switch (f->kind) {
    case FILE_CONSOLE:                 /* 主控台的 refs 不會到 0 */
        break;
    case FILE_PIPE_READ:
    case FILE_PIPE_WRITE:
        pipe_close(f->pipe, f->kind == FILE_PIPE_WRITE);
        break;
    case FILE_SOCKET:
        sock_close(f->sock);
        break;
    case FILE_SCREEN:
        screen_leave();
        break;
    case FILE_SHM:
        shm_free(f->shm);
        break;
    case FILE_PTY_MASTER:
    case FILE_PTY_SLAVE:
        pty_close(f->pty, f->kind == FILE_PTY_MASTER);
        break;
    case FILE_FAT:
        irq = irq_save();
        for (struct file **p = &open_files; *p; p = &(*p)->next_open) {
            if (*p == f) {
                *p = f->next_open;
                break;
            }
        }
        irq_restore(irq);
    }
    kfree(f);
}

void file_share(struct process *to, const struct process *from, int n) {
    for (int fd = 0; fd < n; fd++) {
        to->files[fd] = from->files[fd];
        if (to->files[fd]) {
            file_hold(to->files[fd]);
        }
    }
}

/* Step 27：一條 pipe 是兩個開檔物件，讀端與寫端各一個，佔兩個最小的空號 */
static int pair(struct task *t, int fds[2], enum file_kind first, enum file_kind second, void *(*create)(void)) {
    fds[0] = free_fd(t, 0);
    fds[1] = fds[0] < 0 ? -1 : free_fd(t, fds[0] + 1);
    if (fds[1] < 0) {
        return -EMFILE;
    }
    void *both = create();
    struct file *f[2] = { kmalloc(sizeof(struct file)), kmalloc(sizeof(struct file)) };
    if (!both || !f[0] || !f[1]) {
        kfree(f[0]);
        kfree(f[1]);
        kfree(both);
        return -ENOMEM;
    }
    for (int i = 0; i < 2; i++) {
        *f[i] = (struct file){ .kind = i ? second : first, .refs = 1 };
        if (first == FILE_PIPE_READ) f[i]->pipe = both;
        else                         f[i]->pty = both;
        t->proc->files[fds[i]] = f[i];
    }
    return 0;
}

static void *new_pipe(void) { return pipe_create(); }
static void *new_pty(void)  { return pty_create(); }

int file_pipe(struct task *t, int fds[2]) { return pair(t, fds, FILE_PIPE_READ, FILE_PIPE_WRITE, new_pipe); }
int file_pty(struct task *t, int fds[2])  { return pair(t, fds, FILE_PTY_MASTER, FILE_PTY_SLAVE, new_pty); }

int file_has_pty(const struct process *p, const struct pty *pty) {
    for (int fd = 0; fd < (int)TASK_MAX_FILES; fd++) {
        if (p->files[fd] && p->files[fd]->kind == FILE_PTY_SLAVE && p->files[fd]->pty == pty) return 1;
    }
    return 0;
}

static struct pty *in_pty(const struct process *p) {
    for (int fd = 0; fd <= 2; fd++) {
        if (p->files[fd] && p->files[fd]->kind == FILE_PTY_SLAVE) return p->files[fd]->pty;
    }
    return 0;
}

struct tty *file_tty(const struct process *p) {
    struct pty *pty = in_pty(p);
    return pty ? pty_tty(pty) : &console_tty;
}

void file_say(const struct process *p, const char *s) {
    struct pty *pty = in_pty(p);
    if (pty) pty_print(pty, s);
}

/* Step 32：一個 socket 是一個開檔物件，之後 read、write、close、fork 都照舊 */
/* 新的 socket 佔一個 fd：自己開的（from = 0），或從 from 那個在聽的領來的（Step 48）*/
static int new_socket(struct task *t, int kind, uint32_t timeout_ms, struct socket *from) {
    if (free_fd(t, 0) < 0) {
        return -EMFILE;
    }
    struct file *f = kmalloc(sizeof *f);
    if (!f) {
        return -ENOMEM;
    }
    int e = from ? sock_accept(from, &f->sock) : sock_create(kind, timeout_ms, &f->sock);
    if (e) {
        kfree(f);
        return e;
    }
    f->kind = FILE_SOCKET;
    f->refs = 1;
    f->off = 0;
    return install(t, f);
}

/* Step 52：拿著這個 fd（與它的 mmap）的人都走了，就換回文字。程式當掉、被殺也一樣：行程結束時 fd 全部會關 */
int file_screen(struct task *t, struct screeninfo *info, uint8_t *font) {
    if (free_fd(t, 0) < 0) {
        return -EMFILE;
    }
    struct file *f = kmalloc(sizeof *f);
    if (!f) {
        return -ENOMEM;
    }
    int e = screen_enter(info, font);
    if (e) {
        kfree(f);
        return e;
    }
    *f = (struct file){ .kind = FILE_SCREEN, .refs = 1 };
    return install(t, f);
}

int file_shm(struct task *t, uint32_t size) {
    if (free_fd(t, 0) < 0) {
        return -EMFILE;
    }
    struct file *f = kmalloc(sizeof *f);
    if (!f) {
        return -ENOMEM;
    }
    *f = (struct file){ .kind = FILE_SHM, .refs = 1 };
    int e = shm_create(size, &f->shm);
    if (e) {
        kfree(f);
        return e;
    }
    return install(t, f);
}

static int ready(struct file *f, int out) {
    switch (f->kind) {
    case FILE_CONSOLE:    return out || keyboard_ready();
    case FILE_PIPE_READ:  return out || pipe_ready(f->pipe, 0);  /* 方向反了：馬上拿到 -EBADF，也是不用等 */
    case FILE_PIPE_WRITE: return !out || pipe_ready(f->pipe, 1);
    case FILE_SOCKET:     return sock_ready(f->sock, out);
    case FILE_SCREEN:     return out || input_ready();
    case FILE_PTY_MASTER:
    case FILE_PTY_SLAVE:  return pty_ready(f->pty, f->kind == FILE_PTY_MASTER, out);
    default:              return 1;                              /* 硬碟上的檔案：讀的時候可能要等硬碟，可是一定等得到 */
    }
}

int file_ready(struct task *t, int fd, int want) {
    struct file *f = grab(t, fd);
    if (!f) {
        return POLL_BAD;
    }
    int yes = (want & POLL_IN && ready(f, 0) ? POLL_IN : 0) | (want & POLL_OUT && ready(f, 1) ? POLL_OUT : 0);
    file_put(f);
    return yes;
}

int file_has_screen(const struct process *p) {
    for (int fd = 0; fd < (int)TASK_MAX_FILES; fd++) {
        if (p->files[fd] && p->files[fd]->kind == FILE_SCREEN) return 1;
    }
    for (int i = 0; p->vm && i < VM_AREAS; i++) {
        if (p->vm->area[i].file && p->vm->area[i].file->kind == FILE_SCREEN) return 1;
    }
    return 0;
}

int file_socket(struct task *t, int kind, uint32_t timeout_ms) {
    return new_socket(t, kind, timeout_ms, 0);
}

/* 下面四個都要一個 socket。connect 與 accept 會睡，所以一樣自己拿著（Step 49）。回 0 = 可以用，不然是 -errno */
static int grab_socket(struct task *t, int fd, struct file **f) {
    *f = grab(t, fd);
    if (*f && (*f)->kind != FILE_SOCKET) {
        file_put(*f);
        return -ENOTSOCK;
    }
    return *f ? 0 : -EBADF;
}

int file_bind(struct task *t, int fd, uint32_t port) {
    struct file *f;
    int e = grab_socket(t, fd, &f);
    if (e == 0) {
        e = sock_bind(f->sock, port);
        file_put(f);
    }
    return e;
}

int file_listen(struct task *t, int fd, uint32_t most) {
    struct file *f;
    int e = grab_socket(t, fd, &f);
    if (e == 0) {
        e = sock_listen(f->sock, most);
        file_put(f);
    }
    return e;
}

int file_accept(struct task *t, int fd) {
    struct file *f;
    int e = grab_socket(t, fd, &f);
    if (e == 0) {
        e = new_socket(t, 0, 0, f->sock);
        file_put(f);
    }
    return e;
}

int file_connect(struct task *t, int fd, uint32_t ip, uint32_t port) {
    struct file *f;
    int e = grab_socket(t, fd, &f);
    if (e == 0) {
        e = sock_connect(f->sock, ip, port);
        file_put(f);
    }
    return e;
}

int file_dup2(struct task *t, int from, int to) {
    struct file *f = lookup(t, from);
    if (!f || (uint32_t)to >= TASK_MAX_FILES) {
        return -EBADF;
    }
    if (from != to) {                  /* 一樣的話什麼都不做：先關再抄會把自己關掉 */
        file_hold(f);
        f = swap_fd(t, to, f);         /* 一次換過去（Step 50）：先關再放的話，中間有一下這個號碼是空的，別條剛好在用就拿到 -EBADF */
        if (f) file_put(f);
    }
    return to;
}

void file_close_all(struct process *p) {
    for (int fd = 0; fd < (int)TASK_MAX_FILES; fd++) {
        struct file *f = p->files[fd];
        if (f) {
            p->files[fd] = 0;
            file_put(f);
        }
    }
}
