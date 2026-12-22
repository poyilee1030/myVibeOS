/* =============================================================================
 * file.c — open / read / close 的實作（Step 19）
 * =============================================================================
 *
 * 【三層】  使用者：fd（小整數）
 *           kernel：task->files[fd] → struct file（位移）→ struct fat_file（檔案本身）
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
#include "task.h"
#include "heap.h"
#include "uaccess.h"
#include "syscall_nr.h"

#define READ_CHUNK 512                 /* kernel 端的緩衝區：一次最多讀這麼多，再 copy_to_user */

/* 拿 fd 對應的開檔物件；fd 超出範圍或沒開 → 0（呼叫者回 -EBADF）。
 * fd 是使用者給的任何整數：先檢查範圍再當索引，負數也擋（轉成 uint32_t 就很大）。 */
static struct file *lookup(struct task *t, int fd) {
    if ((uint32_t)fd < FD_FIRST || (uint32_t)fd >= TASK_MAX_FILES) {
        return 0;
    }
    return t->files[fd];
}

/* Step 23：每個目錄項現在被幾個 fd 開著（所有行程加起來）。開著的檔案不准刪、不准清空：
 * 每個 fd 有自己那一份 struct fat_file，刪掉之後它還指著已經還回去的 cluster */
#define MAX_ENTRIES 512
static uint8_t open_count[MAX_ENTRIES];

static int is_open(const char *name) {
    struct fat_file ff;
    return fat_open(name, &ff) == 0 && ff.entry < MAX_ENTRIES && open_count[ff.entry];
}

int file_open(struct task *t, const char *name, uint32_t flags) {
    struct fat_file ff;
    int fd = FD_FIRST;
    while (fd < (int)TASK_MAX_FILES && t->files[fd]) {
        fd++;                          /* 最小的空號 */
    }
    if (fd == (int)TASK_MAX_FILES) {
        return -EMFILE;                /* 先看有沒有空號、先配好記憶體：不要先建檔（或清空檔案）才失敗 */
    }
    struct file *f = kmalloc(sizeof *f);
    if (!f) {
        return -ENOMEM;
    }
    int err = 0;
    mutex_lock(&fat_lock);             /* Step 25：到 open_count 加一為止是同一件事：中間不能有別人來刪這個檔 */
    if (flags & O_CREATE) {
        if (is_open(name)) {
            err = -EBUSY;              /* 別的 fd 開著它：清空會讓那個 fd 指著還回去的 cluster */
        } else {
            int r = fat_create(name, &ff);
            err = r == 0 ? 0 : r == -2 ? -EINVAL : r == -3 ? -ENOSPC : -EIO;
        }
    } else if (fat_open(name, &ff) != 0) {
        err = -ENOENT;
    }
    if (err == 0 && ff.entry >= MAX_ENTRIES) {
        err = -EIO;
    }
    if (!err) {
        open_count[ff.entry]++;
    }
    mutex_unlock(&fat_lock);
    if (err) {
        kfree(f);
        return err;
    }
    f->f = ff;
    f->off = 0;
    f->refs = 1;
    t->files[fd] = f;
    return fd;
}

int file_unlink(const char *name) {
    mutex_lock(&fat_lock);
    int busy = is_open(name);
    int r = busy ? 0 : fat_unlink(name);
    mutex_unlock(&fat_lock);
    return busy ? -EBUSY : r == 0 ? 0 : r == -1 ? -ENOENT : -EIO;
}

/* do_read、do_write：拿著 fat_lock 做事的那一半。中途返回的地方很多，鎖放在外面一層拿、一層放，不會漏放 */
static int do_read(struct file *f, uint32_t ubuf, uint32_t len) {
    uint8_t buf[READ_CHUNK];           /* kernel 堆疊上（每個 task 4 KB，夠用）*/
    if (copy_to_user(ubuf, "", 0) != 0) {
        return -EFAULT;                /* 長度 0、或已經在檔尾，也要求指標本身合理（和 write 一樣）*/
    }
    uint32_t done = 0;
    while (done < len) {
        uint32_t n = len - done < READ_CHUNK ? len - done : READ_CHUNK;
        fat_refresh(&f->f);            /* Step 23：別的 fd 可能寫過：大小與第一個 cluster 以目錄項為準 */
        int got = fat_read(&f->f, f->off, buf, n);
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
        if (fat_refresh(&f->f) != 0) {
            return done ? (int)done : -EIO;
        }
        int put = fat_write(&f->f, f->off, buf, n);
        if (put > 0) {
            f->off += (uint32_t)put;
            done += (uint32_t)put;
        }
        if (put != (int)n) {           /* 磁碟滿了或寫失敗：已經寫的先算數 */
            if (done) {
                return (int)done;
            }
            return fat_free_clusters() == 0 ? -ENOSPC : -EIO;
        }
    }
    return (int)done;
}

int file_read(struct task *t, int fd, uint32_t ubuf, uint32_t len) {
    struct file *f = lookup(t, fd);
    if (!f) {
        return -EBADF;
    }
    mutex_lock(&fat_lock);
    int r = do_read(f, ubuf, len);
    mutex_unlock(&fat_lock);
    return r;
}

int file_write(struct task *t, int fd, uint32_t ubuf, uint32_t len) {
    struct file *f = lookup(t, fd);
    if (!f) {
        return -EBADF;
    }
    mutex_lock(&fat_lock);
    int r = do_write(f, ubuf, len);
    mutex_unlock(&fat_lock);
    return r;
}

/* 不拿 fat_lock：不碰 FAT 的緩衝區，而且 reap 會在 schedule 裡呼叫它（那裡不能睡）*/
int file_close(struct task *t, int fd) {
    struct file *f = lookup(t, fd);
    if (!f) {
        return -EBADF;                 /* 沒開、或關過了：不能 kfree 第二次 */
    }
    t->files[fd] = 0;                  /* 先拿掉、再釋放：表裡不留指向已釋放記憶體的指標 */
    if (--f->refs) {
        return 0;                      /* Step 26：另一個行程的 fd 還指著它 */
    }
    if (f->f.entry < MAX_ENTRIES && open_count[f->f.entry]) {
        open_count[f->f.entry]--;
    }
    kfree(f);
    return 0;
}

void file_share_all(struct task *to, const struct task *from) {
    for (int fd = FD_FIRST; fd < (int)TASK_MAX_FILES; fd++) {
        to->files[fd] = from->files[fd];
        if (to->files[fd]) {
            to->files[fd]->refs++;
        }
    }
}

void file_close_all(struct task *t) {
    for (int fd = FD_FIRST; fd < (int)TASK_MAX_FILES; fd++) {
        if (t->files[fd]) {
            file_close(t, fd);
        }
    }
}

uint32_t file_count(const struct task *t) {
    uint32_t n = 0;
    for (uint32_t fd = FD_FIRST; fd < TASK_MAX_FILES; fd++) {
        n += t->files[fd] != 0;
    }
    return n;
}
