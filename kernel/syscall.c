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

extern void syscall_stub(void);       /* isr_stubs.S */

typedef int32_t (*syscall_fn)(struct regs *r);

static int32_t sys_exit(struct regs *r) {
    task_exit_with((int32_t)r->ebx);   /* 不返回：這個 task 變成 zombie，等 task_wait 收結束碼 */
}

static int32_t sys_write(struct regs *r) {
    uint32_t fd = r->ebx, buf = r->ecx, len = r->edx;
    if (fd >= FD_FIRST) {
        return file_write(task_current(), (int)fd, buf, len);   /* Step 23：檔案 */
    }
    if (fd != 1 && fd != 2) {
        return -EBADF;                 /* 1（標準輸出）與 2（標準錯誤，Step 19）都是主控台：VGA 與序列埠 */
    }
    if (len > 4096) {
        return -EINVAL;
    }
    /* Step 18：一段一段抄進 kernel 堆疊上的緩衝區再印，不直接讀使用者的記憶體。
     * 每一段不跨頁，所以中途抄不到的那一段一定從壞的那一頁開始：回傳已經寫出去的數量（壞頁之前的 bytes 都印了），
     * 一個都沒寫才回 -EFAULT（和 Linux 一樣）。 */
    char chunk[128];
    if (len == 0) {
        return copy_from_user(chunk, buf, 0) ? -EFAULT : 0;   /* 長度 0 也要求指標本身合理（和 Step 15 一樣）*/
    }
    uint32_t done = 0;
    while (done < len) {
        uint32_t n = len - done < sizeof chunk ? len - done : sizeof chunk;
        uint32_t room = PAGE_SIZE - ((buf + done) & 0xFFF);    /* 每段不跨頁：抄不到的那一段正好從壞的那一頁開始 */
        if (n > room) {
            n = room;
        }
        if (copy_from_user(chunk, buf + done, n) != 0) {
            return done ? (int32_t)done : -EFAULT;
        }
        for (uint32_t i = 0; i < n; i++) {
            vga_putchar(chunk[i]);
        }
        done += n;
    }
    return (int32_t)len;
}

static int32_t sys_getpid(struct regs *r) {
    (void)r;
    return (int32_t)task_current()->pid;
}

static int32_t sys_yield(struct regs *r) {
    (void)r;
    task_yield();
    return 0;
}

/* Step 19：檔案。檔名先抄進 kernel（有長度上限），之後只用 kernel 的那一份 */
static int32_t sys_open(struct regs *r) {
    char name[NAME_MAX + 1];
    int n = copy_str_from_user(name, r->ebx, sizeof name);
    if (n < 0) {
        return n;                      /* -EFAULT 或 -ENAMETOOLONG */
    }
    return file_open(task_current(), name, r->ecx);   /* Step 23：第二個參數是 flags */
}

/* Step 20：fd 0 是鍵盤。沒有按鍵就等。Step 25 起睡在鍵盤的 wait queue 上，IRQ1 收到按鍵時叫醒（之前是每個中斷醒來看一次）。
 *  system call 進來時中斷是關的（interrupt gate），所以「檢查完沒有按鍵」和「睡下去」之間不會漏掉 IRQ1；
 *  睡著時換成別的 task，中斷跟著它開回來。只按 Shift 之類翻不出字元的，醒來看一下、再睡。
 *  有按鍵之後，把緩衝區裡現有的都拿走（最多 len 個、到 Enter 為止），不等湊滿 len：使用者要的是「有什麼就先給我」。 */
static int32_t read_console(uint32_t ubuf, uint32_t len) {
    uint32_t most = len < 64 ? len : 64;   /* 這一次最多交出去的字數 */
    if (!user_range_ok(ubuf, most, 1)) {
        return -EFAULT;                /* 先確定放得下，才從鍵盤緩衝區拿：拿了就放不回去 */
    }
    if (len == 0) {
        return 0;
    }
    int c;
    while ((c = keyboard_getchar()) < 0) {
        keyboard_wait();
    }
    char buf[64];
    uint32_t n = 0;
    buf[n++] = (char)c;
    /* Step 21：拿到 Enter 就停（終端機的「一行一行」模式）。後面的按鍵留在緩衝區給下一次 read，
     * 可能是別的程式：shell 讀完「run echoline」那一行之後，接著打的字是 echoline 的 */
    while (n < len && n < sizeof buf && buf[n - 1] != '\n' && (c = keyboard_getchar()) >= 0) {
        buf[n++] = (char)c;
    }
    return copy_to_user(ubuf, buf, n) == 0 ? (int32_t)n : -EFAULT;
}

static int32_t sys_read(struct regs *r) {
    if (r->ebx == 0) {
        return read_console(r->ecx, r->edx);
    }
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
    char name[NAME_MAX + 1];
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
    if (e == PROC_NOT_FOUND) return -ENOENT;
    if (e == PROC_BAD_ELF)   return -ENOEXEC;
    if (e != 0)              return -ENOMEM;
    return (int32_t)pid;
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
    if (process_wait(pid, &code) != 0) {
        return -ECHILD;
    }
    if (ucode) {
        copy_to_user(ucode, &code, sizeof code);   /* 上面檢查過、等的期間頁表沒人會動：不會失敗 */
    }
    return 0;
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
    struct fat_file f;
    struct dirent d;
    zero(&d, sizeof d);
    mutex_lock(&fat_lock);
    int found = fat_dir(r->ebx, &f);
    mutex_unlock(&fat_lock);
    if (found) {
        d.size = f.size;
        copy_name(d.name, f.name, sizeof d.name);
    }
    if (copy_to_user(r->ecx, &d, sizeof d) != 0) {
        return -EFAULT;
    }
    return found;
}

static int32_t sys_sysinfo(struct regs *r) {
    struct sysinfo info;
    struct kbd_stats ks;
    uint32_t free_blocks;
    zero(&info, sizeof info);
    info.ticks = pit_ticks();
    info.hz = PIT_HZ;
    info.free_frames = pmm_free_count();
    info.heap_ok = heap_walk(&info.heap_blocks, &free_blocks, &info.heap_free, &info.heap_pages) == 0;
    keyboard_stats(&ks);
    info.kbd_dropped = ks.dropped;
    return copy_to_user(r->ebx, &info, sizeof info) ? -EFAULT : 0;
}

#define PS_MAX 16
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
    struct task_info info[PS_MAX];
    uint32_t n = task_snapshot(info, max);
    for (uint32_t i = 0; i < n; i++) {
        struct psent e;
        zero(&e, sizeof e);
        e.pid = info[i].pid;
        copy_name(e.state, task_state_name(info[i].state), sizeof e.state);
        copy_name(e.name, info[i].name, sizeof e.name);
        copy_to_user(ubuf + i * sizeof e, &e, sizeof e);   /* 上面檢查過整段：不會失敗 */
    }
    return (int32_t)n;
}

/* Step 23：刪檔。檔名先抄進 kernel，和 open 一樣 */
static int32_t sys_unlink(struct regs *r) {
    char name[NAME_MAX + 1];
    int n = copy_str_from_user(name, r->ebx, sizeof name);
    if (n < 0) {
        return n;
    }
    return file_unlink(name);
}

/* Step 24：使用者 heap。只准往上長：往下縮要還頁，而 malloc 不會用到 */
static int32_t sys_sbrk(struct regs *r) {
    struct task *t = task_current();
    if ((int32_t)r->ebx < 0) {
        return -EINVAL;
    }
    if (t->cr3 == 0) {
        return -EINVAL;                /* 沒有自己的位址空間（kernel 的測試直接呼叫）：沒有 heap 可以長 */
    }
    return brk_grow(t->cr3, &t->brk, r->ebx);
}

/* Step 25：毫秒換成 tick 要無條件進位，再加 1：現在這個 tick 已經過了一部分，只等 N 個「下一個 tick」會少睡最多一個 tick */
static int32_t sys_sleep(struct regs *r) {
    uint32_t ms = r->ebx, per_tick = 1000 / PIT_HZ;
    if ((int32_t)ms < 0) {
        return -EINVAL;
    }
    task_sleep(ms / per_tick + (ms % per_tick != 0) + 1);
    return 0;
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
    [SYS_READDIR] = sys_readdir,
    [SYS_SYSINFO] = sys_sysinfo,
    [SYS_PS]     = sys_ps,
    [SYS_REBOOT] = sys_reboot,
    [SYS_UNLINK] = sys_unlink,
    [SYS_SBRK]   = sys_sbrk,
    [SYS_SLEEP]  = sys_sleep,
    [SYS_FORK]   = sys_fork,
    [SYS_EXEC]   = sys_exec,
};

void syscall_handler(struct regs *r);  /* 給 -Wmissing-prototypes 類警告一個交代 */

void syscall_handler(struct regs *r) {
    uint32_t n = r->eax;
    r->eax = (n < SYS_COUNT && table[n]) ? (uint32_t)table[n](r) : (uint32_t)-ENOSYS;
}

void syscall_init(void) {
    idt_set_gate_user(SYSCALL_VECTOR, (uint32_t)syscall_stub);
}
