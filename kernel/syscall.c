/* =============================================================================
 * syscall.c — system call 的分派與實作（Step 15）
 * =============================================================================
 *
 * 【入口】使用者程式執行 int 0x80 → CPU 查 IDT 第 0x80 格。這一格的 DPL 是 3，ring 3 才准用
 *  （其他格 DPL 0：ring 3 打 int 0x0E 之類會 #GP）。之後的路和硬體中斷一樣：TSS 的 esp0 →
 *  stub 推向量 → syscall_common 存暫存器 → syscall_handler(regs)。
 *  回傳值寫進 regs->eax：syscall_common 還原暫存器時會把它 pop 回 eax，iret 之後使用者看到的就是它。
 *
 * 【不信任使用者】參數是使用者給的任何數字。指標一定要先檢查：在使用者區、每一頁都存在、
 *  都有 PG_USER。不檢查的話，使用者可以叫 kernel 替它讀 kernel 的記憶體，
 *  或給一個沒映射的位址，讓 kernel 自己在 ring 0 #PF（整台機器停下來）。
 *  Step 18 起 system call 不直接解參考使用者的指標：一律用 uaccess.h 的 copy_from_user / copy_to_user
 *  （檢查和複製綁在一起，不會有「檢查了、卻讀了別的位址」或「忘了檢查」的地方）。
 * ========================================================================== */

#include "syscall.h"
#include "idt.h"
#include "isr.h"
#include "task.h"
#include "tcp.h"
#include "uaccess.h"
#include "pmm.h"
#include "file.h"
#include "process.h"
#include "keyboard.h"
#include "paging.h"
#include "vga.h"
#include "fat.h"
#include "heap.h"
#include "pit.h"
#include "io.h"
#include "signal.h"
#include "smp.h"
#include "vm.h"
#include "disk.h"
#include "swap.h"
#include "futex.h"
#include "screen.h"
#include "poll.h"

extern void syscall_stub(void);       /* isr_stubs.S */

typedef int32_t (*syscall_fn)(struct regs *r);

static int32_t sys_exit(struct regs *r) {
    task_exit_with((int32_t)r->ebx);   /* 不返回：這個 task 變成 zombie，等 task_wait 收結束碼 */
}

/* Step 27：fd 0、1、2 也查表，和其他的 fd 一樣。它們指到主控台、檔案還是 pipe，system call 不用知道 */
static int32_t sys_write(struct regs *r) {
    return file_write(task_current(), (int)r->ebx, r->ecx, r->edx);
}

static int32_t sys_getpid(struct regs *r) {
    (void)r;
    return (int32_t)task_current()->proc->pid;
}

static int32_t sys_yield(struct regs *r) {
    (void)r;
    task_yield();
    return 0;
}

/* Step 19：檔案。檔名先抄進 kernel（有長度上限），之後只用 kernel 的那一份。Step 38 起可以是整條路徑 */
static int32_t sys_open(struct regs *r) {
    char name[PATH_MAX + 1];
    int n = copy_str_from_user(name, r->ebx, sizeof name);
    if (n < 0) {
        return n;                      /* -EFAULT 或 -ENAMETOOLONG */
    }
    return file_open(task_current(), name, r->ecx);   /* Step 23：第二個參數是 flags */
}

static int32_t sys_lseek(struct regs *r) {
    return file_lseek(task_current(), (int)r->ebx, (int32_t)r->ecx, r->edx);
}

static int32_t sys_read(struct regs *r) {
    return file_read(task_current(), (int)r->ebx, r->ecx, r->edx);
}

/* args_from_user（Step 24）：呼叫者的 argv → kernel 的一份。趁目前的 CR3 還是呼叫者的時候全部抄完。
 *  要檢查的有兩層：指標陣列本身（一次讀一個，讀到 0 為止），以及陣列裡的每一個指標指到的字串。
 *  任何一個不能讀 -EFAULT；第 9 個不是 0、或字串加起來超過 256 bytes -E2BIG。 */
static int args_from_user(struct exec_args *a, uint32_t uargv) {
    a->argc = a->len = 0;
    for (uint32_t i = 0; ; i++) {
        uint32_t p;
        if (copy_from_user(&p, uargv + 4 * i, 4) != 0) {
            return -EFAULT;
        }
        if (p == 0) {
            return 0;
        }
        if (i == ARG_COUNT_MAX) {
            return -E2BIG;
        }
        int n = copy_str_from_user(a->text + a->len, p, ARG_BYTES_MAX - a->len);
        if (n < 0) {
            return n == -EFAULT ? -EFAULT : -E2BIG;   /* 剩下的空間裡找不到結尾的 0：太長了 */
        }
        a->off[i] = a->len;
        a->len += (uint32_t)n + 1;
        a->argc = i + 1;
    }
}

/* spawn 與 exec 的前半一樣（Step 26）：檔名與 argv 都先抄進 kernel，之後不再碰使用者的記憶體 */
static int32_t start_program(struct regs *r, int in_place) {
    char name[PATH_MAX + 1];
    int n = copy_str_from_user(name, r->ebx, sizeof name);
    if (n < 0) {
        return n;
    }
    struct exec_args *args = 0;
    if (r->ecx) {                      /* Step 24：argv。放在 heap，不放在 4 KB 的 kernel 堆疊上 */
        args = kmalloc(sizeof *args);
        if (!args) {
            return -ENOMEM;
        }
        n = args_from_user(args, r->ecx);
        if (n < 0) {
            kfree(args);
            return n;
        }
    }
    uint32_t pid = 0;
    int e = in_place ? process_exec(name, args, r) : process_spawn(name, args, &pid);
    kfree(args);                       /* 已經排進新程式的堆疊了（kfree(0) 什麼都不做）*/
    return e != 0 ? e : (int32_t)pid;
}

/* Step 20：行程。spawn 回傳子行程的 pid；它和呼叫者同時存在、輪流跑，呼叫者用 wait 收它的結束碼 */
static int32_t sys_spawn(struct regs *r) {
    return start_program(r, 0);
}

static int32_t sys_fork(struct regs *r) {
    return process_fork(r);
}

/* Step 26：成功的話 r 已經是新程式的起點，這裡的 0 變成它一開始的 eax，舊程式永遠看不到 */
static int32_t sys_exec(struct regs *r) {
    return start_program(r, 1);
}

static int32_t sys_wait(struct regs *r) {
    uint32_t pid = r->ebx, ucode = r->ecx;
    int32_t code = 0;
    /* 先檢查放結束碼的地方：等完才發現指標是壞的，結束碼就交不出去、也收不回來了（子行程已經回收）。
     * 只檢查、不寫：失敗的 system call 不該改到使用者的記憶體。ucode = 0 表示不要結束碼。 */
    if (ucode && !user_range_ok(ucode, sizeof code, 1)) {
        return -EFAULT;
    }
    int e = process_wait(pid, &code);
    if (e != 0) {
        return e == -EINTR ? -EINTR : -ECHILD;
    }
    /* 位址沒問題，只剩一種會失敗：那一頁在硬碟上，讀不出來（Step 35）。結束碼沒交到，不能說成功 */
    return ucode && copy_to_user(ucode, &code, sizeof code) != 0 ? -EFAULT : 0;
}

/* Step 27：fds 指到兩個 int：fds[0] 是讀端、fds[1] 是寫端。先確定放得下才建 */
static int32_t new_pair(struct regs *r, int (*make)(struct task *t, int fds[2])) {
    int fds[2];
    if (!user_range_ok(r->ebx, sizeof fds, 1)) {
        return -EFAULT;
    }
    int e = make(task_current(), fds);
    if (e == 0 && copy_to_user(r->ebx, fds, sizeof fds) != 0) {
        file_close(task_current(), fds[0]);    /* 號碼交不到程式手上，它就沒辦法關 */
        file_close(task_current(), fds[1]);
        return -EFAULT;
    }
    return e;
}

static int32_t sys_pipe(struct regs *r) { return new_pair(r, file_pipe); }
static int32_t sys_pty(struct regs *r)  { return new_pair(r, file_pty); }      /* Step 56 */

static int32_t sys_dup2(struct regs *r) {
    return file_dup2(task_current(), (int)r->ebx, (int)r->ecx);
}

static int32_t sys_close(struct regs *r) {
    return file_close(task_current(), (int)r->ebx);
}

/* Step 21：shell 搬到 ring 3 之後，ls、uptime、mem、sleep、ps、reboot 要的東西都只能經過 system call 拿。
 * 共同的寫法：先在 kernel 堆疊上把要給的結構整個清成 0，一欄一欄填，再 copy_to_user 整塊抄出去。
 * 清 0 不是多餘的：沒填到的 byte（例如名字後面）原本是 kernel 堆疊上的舊資料，會跟著抄給使用者。
 * 也不直接把 kernel 自己的 struct（fat_file、task_info）抄出去：那會把 kernel 內部的長相變成 ABI。 */
static void zero(void *p, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        ((char *)p)[i] = 0;
    }
}

static void copy_name(char *dst, const char *src, uint32_t max) {
    for (uint32_t i = 0; i + 1 < max && src[i]; i++) {
        dst[i] = src[i];
    }
}

static int32_t sys_readdir(struct regs *r) {
    char path[PATH_MAX + 1];
    struct fat_file f;
    struct dirent d;
    int n = copy_str_from_user(path, r->ebx, sizeof path);
    if (n < 0) {
        return n;
    }
    zero(&d, sizeof d);
    int found = file_readdir(path, r->ecx, &f);
    if (found < 0) {
        return found;
    }
    if (found) {
        d.size = f.size;
        d.dir = (f.attr & FAT_ATTR_DIR) != 0;
        copy_name(d.name, f.name, sizeof d.name);
    }
    if (copy_to_user(r->edx, &d, sizeof d) != 0) {
        return -EFAULT;
    }
    return found;
}

static int32_t sys_sysinfo(struct regs *r) {
    struct sysinfo info;
    struct kbd_stats ks;
    uint32_t free_blocks;
    zero(&info, sizeof info);
    if (user_pages_in(r->ebx, sizeof info, 1) != 0) {
        return -EFAULT;                /* Step 34：放答案的那一頁可能現在才配。先配好再數，數字才是最新的 */
    }
    info.ticks = pit_ticks();
    info.hz = PIT_HZ;
    info.free_frames = pmm_free_count();
    info.heap_ok = heap_walk(&info.heap_blocks, &free_blocks, &info.heap_free, &info.heap_pages) == 0;
    keyboard_stats(&ks);
    info.kbd_dropped = ks.dropped;
    info.promised = pmm_promised();
    info.disk_reads = disk_reads();
    info.swap_pages = swap_total();
    info.swap_used = swap_total() - swap_free_slots();
    info.swapped_out = swap_stats.out;
    info.swapped_in = swap_stats.in;
    info.text_dropped = swap_stats.dropped;
    info.cpus = smp_count();
    info.syscalls = task_current()->syscalls;
    return copy_to_user(r->ebx, &info, sizeof info) ? -EFAULT : 0;
}

_Static_assert(PS_MAX == MAX_PROCS * THREAD_MAX + 8, "syscall_nr.h 的 PS_MAX 要跟著改");   /* 放在 heap：4 KB 的堆疊放不下 */
static int32_t sys_ps(struct regs *r) {
    uint32_t ubuf = r->ebx, max = r->ecx;
    if ((int32_t)max < 0) {
        return -EINVAL;                /* 負的個數：不要當成很大的無號數、再被夾成 16 */
    }
    if (max > PS_MAX) {
        max = PS_MAX;
    }
    if (!user_range_ok(ubuf, max * sizeof(struct psent), 1)) {
        return -EFAULT;                /* 先確定整段放得下，不要抄到一半才失敗 */
    }
    struct task_info *info = kmalloc((max + 1) * sizeof *info);
    if (!info) {
        return -ENOMEM;
    }
    uint32_t n = task_snapshot(info, max);
    int bad = 0;
    for (uint32_t i = 0; i < n && !bad; i++) {
        struct psent e;
        zero(&e, sizeof e);
        e.pid = info[i].pid;
        e.tid = info[i].tid;
        e.cpu = info[i].state == TASK_RUNNING ? (int)info[i].cpu : -1;
        copy_name(e.state, task_state_name(info[i].state), sizeof e.state);
        copy_name(e.name, info[i].name, sizeof e.name);
        bad = copy_to_user(ubuf + i * sizeof e, &e, sizeof e) != 0;   /* 位址看過了，但是那一頁可能在硬碟上、讀不出來 */
    }
    kfree(info);
    return bad ? -EFAULT : (int32_t)n;
}

/* Step 57：換名字。兩個名字都先抄進 kernel */
static int32_t sys_rename(struct regs *r) {
    char from[PATH_MAX + 1], to[PATH_MAX + 1];
    int n = copy_str_from_user(from, r->ebx, sizeof from);
    if (n >= 0) n = copy_str_from_user(to, r->ecx, sizeof to);
    return n < 0 ? n : file_rename(from, to);
}

/* Step 23：刪檔。檔名先抄進 kernel，和 open 一樣 */
static int32_t sys_unlink(struct regs *r) {
    char name[PATH_MAX + 1];
    int n = copy_str_from_user(name, r->ebx, sizeof name);
    if (n < 0) {
        return n;
    }
    return file_unlink(name);
}

/* Step 38：目錄。mkdir、rmdir、chdir 都是一條路徑，差別只在交給誰 */
static int32_t with_path(struct regs *r, int (*fn)(const char *path)) {
    char path[PATH_MAX + 1];
    int n = copy_str_from_user(path, r->ebx, sizeof path);
    return n < 0 ? n : fn(path);
}

static int32_t sys_mkdir(struct regs *r) { return with_path(r, file_mkdir); }
static int32_t sys_rmdir(struct regs *r) { return with_path(r, file_rmdir); }
static int32_t sys_chdir(struct regs *r) { return with_path(r, file_chdir); }

static int32_t sys_getcwd(struct regs *r) {
    char path[PATH_MAX + 1];
    int n = file_getcwd(path, sizeof path);
    if (n < 0) {
        return n;
    }
    if (r->ecx < (uint32_t)n + 1) {
        return -ERANGE;                /* 不給一半：少了尾巴的路徑是另一個目錄 */
    }
    return copy_to_user(r->ebx, path, (uint32_t)n + 1) != 0 ? -EFAULT : n;
}

/* Step 24：使用者 heap。只准往上長：往下縮要還頁，而 malloc 不會用到 */
static int32_t sys_sbrk(struct regs *r) {
    struct task *t = task_current();
    if ((int32_t)r->ebx < 0) {
        return -EINVAL;
    }
    if (!task_vm(t)) {
        return -EINVAL;                /* 沒有自己的位址空間（kernel 的測試直接呼叫）：沒有 heap 可以長 */
    }
    return vm_sbrk(task_vm(t), r->ebx);     /* Step 34：只答應，用到才配 */
}

/* Step 35：fd = -1 是一塊空的記憶體，不然就是那個檔案從頭起 */
static int32_t sys_mmap(struct regs *r) {
    struct task *t = task_current();
    struct file *f = 0;                /* 問大小、騰位子都可能睡：自己拿一份參考到最後（Step 49）*/
    uint32_t size = 0;
    if ((int32_t)r->ebx != -1) {
        int e = file_to_map(t, (int)r->ebx, &f, &size);
        if (e != 0) {
            return e;
        }
    }
    if (f && f->kind != FILE_FAT) {        /* 畫面（Step 52）與 shm（Step 55）：不是自己一份，寫了別人就看到，所以一定要說 MAP_SHARED */
        int32_t at = -EINVAL;
        if (r->ecx > 0 && r->ecx <= size && r->edx == MAP_SHARED) {
            at = f->kind == FILE_SCREEN ? vm_map_device(task_vm(t), f, screen_frame(), r->ecx) : vm_map_shm(task_vm(t), f, r->ecx);
        }
        file_put(f);
        return at;
    }
    int32_t at = task_vm(t) ? vm_mmap(task_vm(t), f, size, r->ecx, r->edx) : -EINVAL;
    if (f) file_put(f);
    return at;
}

static int32_t sys_shm(struct regs *r) {
    return file_shm(task_current(), r->ebx);
}

/* Step 55：清單抄進來，等到有一個好了，再把 ready 抄回去 */
static int32_t sys_poll(struct regs *r) {
    struct pollent list[POLL_MAX];     /* 512 bytes：4 KB 的堆疊放得下 */
    uint32_t n = r->ecx, bytes = n * sizeof list[0];
    if (n > POLL_MAX) {
        return -EINVAL;
    }
    if (copy_from_user(list, r->ebx, bytes) != 0) {
        return -EFAULT;
    }
    int ready = poll_wait(task_current(), list, n, (int32_t)r->edx);
    return ready >= 0 && copy_to_user(r->ebx, list, bytes) != 0 ? -EFAULT : ready;
}

static int32_t sys_munmap(struct regs *r) {
    struct task *t = task_current();
    return task_vm(t) ? vm_munmap(task_vm(t), r->ebx) : -EINVAL;
}

static int32_t sys_sleep(struct regs *r) {
    if ((int32_t)r->ebx < 0) {
        return -EINVAL;
    }
    return task_sleep(r->ebx ? pit_ms_to_ticks(r->ebx) : 1);   /* sleep(0) 也睡到下一個 tick */
}

/* Step 32：網路。收送用 read、write，所以只多兩個 system call */
static int32_t sys_socket(struct regs *r)  { return file_socket(task_current(), (int)r->ebx, r->ecx); }
static int32_t sys_connect(struct regs *r) { return file_connect(task_current(), (int)r->ebx, r->ecx, r->edx); }
static int32_t sys_bind(struct regs *r)    { return file_bind(task_current(), (int)r->ebx, r->ecx); }      /* Step 48 */
static int32_t sys_listen(struct regs *r)  { return file_listen(task_current(), (int)r->ebx, r->ecx); }
static int32_t sys_accept(struct regs *r)  { return file_accept(task_current(), (int)r->ebx); }

/* 和 ps 一樣：先確定整段放得下。逐格抄：抄的時候可能睡著，那一格已經在自己的堆疊上了 */
static int32_t sys_netstat(struct regs *r) {
    uint32_t ubuf = r->ebx, max = r->ecx, n = 0;
    if ((int32_t)max < 0) {
        return -EINVAL;
    }
    if (max > LISTEN_MAX + TCP_MAX) {
        max = LISTEN_MAX + TCP_MAX;
    }
    if (!user_range_ok(ubuf, max * sizeof(struct connent), 1)) {
        return -EFAULT;
    }
    struct connent e;
    for (uint32_t i = 0; i < LISTEN_MAX + TCP_MAX && n < max; i++) {
        if (tcp_list(i, &e) && copy_to_user(ubuf + n++ * sizeof e, &e, sizeof e) != 0) {
            return -EFAULT;
        }
    }
    return (int32_t)n;
}

/* Step 52：字型有 4 KB，kernel 的堆疊放不下，借 heap。先確定兩個地方都放得下才換模式 */
static int32_t sys_screen_open(struct regs *r) {
    struct screeninfo info;
    if (!user_range_ok(r->ebx, sizeof info, 1) || !user_range_ok(r->ecx, FONT_BYTES, 1)) {
        return -EFAULT;
    }
    uint8_t *font = kmalloc(FONT_BYTES);
    if (!font) {
        return -ENOMEM;
    }
    int fd = file_screen(task_current(), &info, font);
    if (fd >= 0 && (copy_to_user(r->ebx, &info, sizeof info) != 0 || copy_to_user(r->ecx, font, FONT_BYTES) != 0)) {
        file_close(task_current(), fd);
        fd = -EFAULT;
    }
    kfree(font);
    return fd;
}

/* Step 28：signal 與 process group，實作在 signal.c */
static int32_t sys_kill(struct regs *r)      { return signal_kill(r->ebx, (int)r->ecx); }
static int32_t sys_signal(struct regs *r)    { return signal_set((int)r->ebx, r->ecx, r->edx); }
static int32_t sys_sigreturn(struct regs *r) { return signal_return(r); }
static int32_t sys_setpgid(struct regs *r)   { return signal_setpgid(r->ebx, r->ecx); }
static int32_t sys_tcsetpgrp(struct regs *r) { return signal_tcsetpgrp(file_tty(task_current()->proc), r->ebx); }   /* Step 56：改的是自己那個終端機的前景 */

/* Step 49：執行緒 */
static int32_t sys_thread_create(struct regs *r) { return task_thread(r->ebx, r->ecx, r->edx); }
static int32_t sys_gettid(struct regs *r)        { (void)r; return (int32_t)task_current()->pid; }
static int32_t sys_futex_wait(struct regs *r)    { return futex_wait(r->ebx, r->ecx); }   /* Step 51 */
static int32_t sys_futex_wake(struct regs *r)    { return futex_wake(r->ebx, r->ecx); }
static int32_t sys_thread_exit(struct regs *r) {
    task_current()->exit_code = (int32_t)r->ebx;   /* 交給 thread_join；不是行程的結束碼 */
    task_exit();
}

static int32_t sys_thread_join(struct regs *r) {
    uint32_t uvalue = r->ecx;
    int32_t value = 0;
    if (uvalue && !user_range_ok(uvalue, sizeof value, 1)) {
        return -EFAULT;                /* 和 wait 一樣：收走了才發現沒地方放，就再也拿不到了 */
    }
    int e = task_join(r->ebx, &value);
    return e != 0 ? e : uvalue && copy_to_user(uvalue, &value, sizeof value) != 0 ? -EFAULT : 0;
}

/* 8042 鍵盤控制器的 0xFE 命令：拉一下 CPU 的 RESET 線（Step 12 的 reboot 指令搬來這裡）。
 * 任何使用者程式都能呼叫：這是玩具系統；Linux 要求呼叫者有 CAP_SYS_BOOT 的權限。 */
static int32_t sys_reboot(struct regs *r) {
    (void)r;
    vga_write("rebooting...\n");
    for (uint32_t tries = 0; (inb(0x64) & 0x02) && tries < 100000; tries++) {
        /* 先等 8042 的輸入緩衝區空了（狀態 bit 1 = 0）；沒有 8042 的機器上 bit 1 永遠是 1，所以有上限 */
    }
    outb(0x64, 0xFE);
    vga_write("reboot: the keyboard controller did not reset the CPU\n");
    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
    __builtin_unreachable();
}

static const syscall_fn table[SYS_COUNT] = {
    [SYS_EXIT]   = sys_exit,
    [SYS_WRITE]  = sys_write,
    [SYS_GETPID] = sys_getpid,
    [SYS_YIELD]  = sys_yield,
    [SYS_OPEN]   = sys_open,
    [SYS_READ]   = sys_read,
    [SYS_CLOSE]  = sys_close,
    [SYS_SPAWN]  = sys_spawn,
    [SYS_WAIT]   = sys_wait,
    [SYS_LSEEK]  = sys_lseek,
    [SYS_READDIR] = sys_readdir,
    [SYS_SYSINFO] = sys_sysinfo,
    [SYS_PS]     = sys_ps,
    [SYS_REBOOT] = sys_reboot,
    [SYS_UNLINK] = sys_unlink,
    [SYS_RENAME] = sys_rename,
    [SYS_MKDIR] = sys_mkdir,
    [SYS_RMDIR] = sys_rmdir,
    [SYS_CHDIR] = sys_chdir,
    [SYS_GETCWD] = sys_getcwd,
    [SYS_SBRK]   = sys_sbrk,
    [SYS_SLEEP]  = sys_sleep,
    [SYS_FORK]   = sys_fork,
    [SYS_EXEC]   = sys_exec,
    [SYS_PIPE]   = sys_pipe,
    [SYS_DUP2]   = sys_dup2,
    [SYS_KILL]   = sys_kill,
    [SYS_SIGNAL] = sys_signal,
    [SYS_SIGRETURN] = sys_sigreturn,
    [SYS_SETPGID] = sys_setpgid,
    [SYS_TCSETPGRP] = sys_tcsetpgrp,
    [SYS_SOCKET] = sys_socket,
    [SYS_CONNECT] = sys_connect,
    [SYS_NETSTAT] = sys_netstat,
    [SYS_BIND]   = sys_bind,
    [SYS_LISTEN] = sys_listen,
    [SYS_ACCEPT] = sys_accept,
    [SYS_MMAP]   = sys_mmap,
    [SYS_MUNMAP] = sys_munmap,
    [SYS_THREAD_CREATE] = sys_thread_create,
    [SYS_THREAD_EXIT] = sys_thread_exit,
    [SYS_THREAD_JOIN] = sys_thread_join,
    [SYS_GETTID] = sys_gettid,
    [SYS_FUTEX_WAIT] = sys_futex_wait,
    [SYS_FUTEX_WAKE] = sys_futex_wake,
    [SYS_SCREEN_OPEN] = sys_screen_open,
    [SYS_SHM]    = sys_shm,
    [SYS_POLL]   = sys_poll,
    [SYS_PTY]    = sys_pty,
};

/* syscall_free（Step 43）：這個 system call 可以不拿大鎖就開始嗎。問的都是自己的東西（自己的 fd 表），所以問的時候也不用鎖 */
int syscall_free(const struct regs *r) {
    switch (r->eax) {
    case SYS_GETPID:
    case SYS_SBRK:
    case SYS_FUTEX_WAIT:
    case SYS_FUTEX_WAKE:
        return 1;
    case SYS_READ:
    case SYS_WRITE:
        return file_is_pipe(task_current(), (int)r->ebx);
    }
    return 0;
}

void syscall_handler(struct regs *r);  /* 給 -Wmissing-prototypes 類警告一個交代 */

void syscall_handler(struct regs *r) {
    uint32_t n = r->eax;
    task_current()->syscalls++;
    r->eax = (n < SYS_COUNT && table[n]) ? (uint32_t)table[n](r) : (uint32_t)-ENOSYS;
    signal_deliver(r);                 /* Step 28：回傳值已經放好了。有處理函式的話，它跑完才輪到使用者看到這個值 */
}

void syscall_init(void) {
    idt_set_gate_user(SYSCALL_VECTOR, (uint32_t)syscall_stub);
}
