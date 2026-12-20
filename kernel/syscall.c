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

extern void syscall_stub(void);       /* isr_stubs.S */

typedef int32_t (*syscall_fn)(struct regs *r);

static int32_t sys_exit(struct regs *r) {
    task_exit_with((int32_t)r->ebx);   /* 不返回：這個 task 變成 zombie，等 task_wait 收結束碼 */
}

static int32_t sys_write(struct regs *r) {
    uint32_t fd = r->ebx, buf = r->ecx, len = r->edx;
    if (fd != 1 && fd != 2) {
        return -EBADF;                 /* 1（標準輸出）與 2（標準錯誤，Step 19）都是主控台：VGA 與序列埠；檔案還不能寫 */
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
    return file_open(task_current(), name);
}

/* Step 20：fd 0 是鍵盤。沒有按鍵就等：開中斷、hlt，下一個中斷（IRQ1 的按鍵、IRQ0 的計時器）叫醒它再看一次。
 *  system call 進來時中斷是關的（interrupt gate），如果在這裡關著中斷空轉，IRQ1 永遠進不來，按鍵永遠等不到。
 *  「sti; hlt」連在一起：sti 要到下一條指令之後才生效，所以「檢查完沒有按鍵」和「睡下去」之間不會漏掉中斷。
 *  有按鍵之後，把緩衝區裡現有的都拿走（最多 len 個），不等湊滿 len：使用者要的是「有什麼就先給我」。 */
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
        __asm__ volatile ("sti; hlt; cli");   /* 睡到下一個中斷；IRQ0 也可能在這裡把 CPU 換給別的 task */
    }
    char buf[64];
    uint32_t n = 0;
    buf[n++] = (char)c;
    while (n < len && n < sizeof buf && (c = keyboard_getchar()) >= 0) {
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

/* Step 20：行程。spawn 回傳子行程的 pid；它和呼叫者同時存在、輪流跑，呼叫者用 wait 收它的結束碼 */
static int32_t sys_spawn(struct regs *r) {
    char name[NAME_MAX + 1];
    int n = copy_str_from_user(name, r->ebx, sizeof name);
    if (n < 0) {
        return n;
    }
    uint32_t pid;
    int e = process_spawn(name, &pid);
    if (e == PROC_NOT_FOUND) return -ENOENT;
    if (e == PROC_BAD_ELF)   return -ENOEXEC;
    if (e != 0)              return -ENOMEM;
    return (int32_t)pid;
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
};

void syscall_handler(struct regs *r);  /* 給 -Wmissing-prototypes 類警告一個交代 */

void syscall_handler(struct regs *r) {
    uint32_t n = r->eax;
    r->eax = (n < SYS_COUNT && table[n]) ? (uint32_t)table[n](r) : (uint32_t)-ENOSYS;
}

void syscall_init(void) {
    idt_set_gate_user(SYSCALL_VECTOR, (uint32_t)syscall_stub);
}
