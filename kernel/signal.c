/* =============================================================================
 * signal.c — signal 與 process group（Step 28）
 * =============================================================================
 *
 * 【送和收分開】Ctrl+C 發生在 IRQ1 裡，那時在跑的是誰都有可能；目標可能睡著、可能拿著 mutex。
 *  所以送的人只記一個位元，真正處理的是目標自己：它要從 kernel 回 ring 3 的時候，手上一定沒有鎖、
 *  沒有做到一半的事，這時結束它最安全。死迴圈的程式不呼叫 kernel 也沒關係：每個 tick 都會進出一次。
 *
 * 【睡著的】要回到 ring 3 得先醒過來。能被打斷的睡法（sleep_on_intr）會被叫醒、回 -EINTR，一路返回到門口；
 *  等 mutex 的不行：那是別人馬上就會放的，中途離開的話要改的資料會停在一半。
 *
 * 【處理函式在 ring 3 跑】kernel 不能自己呼叫它（那會用 ring 0 的權限執行使用者的程式）。作法是改 iret 的目的地：
 *  把被打斷的現場抄到使用者的堆疊上，eip 換成處理函式。它 ret 時跳到 ulib.h 的 sig_return，用 sigreturn 把現場拿回來。
 *  那份現場放在使用者改得到的地方，所以拿回來時段暫存器與 eflags 都不相信它。
 *
 * 【process group】一條管線是一組，Ctrl+C 送給「前景」那一組的每一個。shell 自己是另一組，所以不會跟著死。
 * ========================================================================== */

#include "signal.h"
#include "io.h"
#include "isr.h"
#include "lock.h"
#include "print.h"
#include "process.h"
#include "syscall_nr.h"
#include "task.h"
#include "uaccess.h"
#include "vga.h"
#include "wait.h"

#define BIT(sig)  (1u << (sig))
#define VALID     (BIT(SIGINT) | BIT(SIGKILL) | BIT(SIGPIPE) | BIT(SIGTERM))

static uint32_t foreground;            /* 前景的 pgid；0 = 沒有（shell 還沒啟動）*/

/* 使用者堆疊上的框架（由低往高）：處理函式看起來就像被人用一個參數呼叫 */
struct sigframe {
    uint32_t ret;                      /* 返回位址：ulib.h 的 sig_return */
    uint32_t sig;                      /* 參數 */
    struct regs regs;                  /* 被打斷時的現場 */
    uint32_t blocked;
};

static int valid(int sig) {
    return sig > 0 && sig < NSIG && (VALID & BIT(sig));
}

int signal_pending(const struct task *t) {
    return (t->pending & ~t->blocked) != 0;
}

void signal_send(struct task *t, int sig) {
    uint32_t flags = irq_save();
    sched_lock();                      /* Step 43：和「看有沒有、再睡下去」（wait.c）用同一把，中間插不進來 */
    if (t->handler[sig] != SIG_IGN) {  /* 忽略的連記都不記，也不把它吵醒 */
        t->pending |= BIT(sig);
        if (t->state == TASK_BLOCKED && t->interruptible && signal_pending(t)) {
            wait_remove(t);
            task_ready(t);
        }
    }
    sched_unlock();
    irq_restore(flags);
}

/* 收得到 signal 的只有使用者行程：pid 0 與 kernel thread 沒有「回 ring 3 的門口」 */
static int is_process(const struct task *t) {
    return t->cr3 != 0;
}

/* 沿著環找 pid；沒有回 0。中斷要關著 */
static struct task *find(uint32_t pid) {
    struct task *t = task_current();
    do {
        if (t->pid == pid) return t;
        t = t->next;
    } while (t != task_current());
    return 0;
}

/* 還有沒有人在這一組（結束了、還沒被 wait 的也算：管線的第一段可能先走）*/
static int group_exists(uint32_t pgid) {
    struct task *t = task_current();
    do {
        if (is_process(t) && t->pgid == pgid) return 1;
        t = t->next;
    } while (t != task_current());
    return 0;
}

void signal_foreground(int sig) {
    uint32_t flags = irq_save();
    struct task *t = task_current();
    do {
        if (foreground && is_process(t) && t->pgid == foreground && t->state != TASK_ZOMBIE) {
            signal_send(t, sig);
        }
        t = t->next;
    } while (t != task_current());
    irq_restore(flags);
}

int32_t signal_kill(uint32_t pid, int sig) {
    if (!valid(sig)) {
        return -EINVAL;
    }
    struct task *t = find(pid);
    if (!t || t->state == TASK_ZOMBIE) {
        return -ESRCH;
    }
    if (!is_process(t)) {
        return -EPERM;
    }
    signal_send(t, sig);               /* 送給自己也一樣：這個 system call 回去的時候就處理 */
    return 0;
}

int32_t signal_set(int sig, uint32_t handler, uint32_t restorer) {
    if (!valid(sig) || sig == SIGKILL) {
        return -EINVAL;
    }
    struct task *t = task_current();
    t->handler[sig] = handler;         /* 位址不檢查：指錯的話，跳過去的時候在 ring 3 #PF，只害到自己 */
    t->restorer = restorer;
    if (handler == SIG_IGN) {
        t->pending &= ~BIT(sig);
    }
    return 0;
}

void signal_exec(struct task *t) {
    for (int sig = 0; sig < NSIG; sig++) {
        if (t->handler[sig] != SIG_IGN) t->handler[sig] = SIG_DFL;
    }
    t->blocked = 0;
}

/* 框架放不下、或拿不回來：使用者的堆疊壞了。沒有辦法告訴它，只能結束（和 #PF 一樣 -1）*/
static void bad_stack(void) {
    vga_write("signal: pid ");
    print_dec(task_current()->pid);
    vga_write(" has no usable stack, killed\n");
    task_exit_with(-1);
}

void signal_deliver(struct regs *r) {
    struct task *t = task_current();
    if ((r->cs & 3) != 3 || !signal_pending(t)) {
        return;                        /* 回 ring 0：kernel 做到一半，等它做完 */
    }
    klock_need();                      /* Step 43：有的 system call 沒有拿大鎖就進來了 */
    uint32_t ready = t->pending & ~t->blocked;
    int sig = SIGKILL;
    if (!(ready & BIT(SIGKILL))) {
        for (sig = 1; !(ready & BIT(sig)); sig++) {
        }
    }
    t->pending &= ~BIT(sig);
    if (t->handler[sig] == SIG_DFL) {
        task_exit_with(128 + sig);     /* 自己走出去：fd 當場關掉，pipe 的另一端馬上知道 */
    }

    struct sigframe f = { t->restorer, (uint32_t)sig, *r, t->blocked };
    uint32_t sp = ((r->useresp - sizeof f) & ~15u) - 4;   /* 進入函式時 esp + 4 是 16 的倍數（ABI）*/
    f.regs.esp = f.regs.int_no = f.regs.err_code = 0;   /* pusha 存的 esp 是 kernel 堆疊的位址：不給使用者看，回來也用不到 */
    if (copy_to_user(sp, &f, sizeof f) != 0) {
        bad_stack();
    }
    t->blocked |= BIT(sig);            /* 處理完之前，同一個先等著 */
    r->useresp = sp;
    r->eip = t->handler[sig];
    r->eflags = 0x202;
}

/* sigreturn：處理函式已經把 ret 那一格彈掉，useresp 指著 sig */
int32_t signal_return(struct regs *r) {
    struct sigframe f;
    if (copy_from_user(&f.sig, r->useresp, sizeof f - sizeof f.ret) != 0) {
        bad_stack();
    }
    *r = f.regs;
    r->cs = 0x1B;                      /* 這幾個不能照單全收：cs = 8 就回到 ring 0 了 */
    r->ss = r->ds = r->es = r->fs = r->gs = 0x23;
    r->eflags = (r->eflags & 0xCD5) | 0x202;   /* 只留運算的旗標（CF PF AF ZF SF DF OF）；IF 一定開、IOPL 一定 0 */
    task_current()->blocked = f.blocked & VALID & ~BIT(SIGKILL);
    return (int32_t)r->eax;            /* 被打斷的 system call 的回傳值，或迴圈裡的 eax */
}

int32_t signal_setpgid(uint32_t pid, uint32_t pgid) {
    uint32_t me = task_current()->pid;
    pid = pid ? pid : me;
    pgid = pgid ? pgid : pid;
    struct task *t = find(pid);
    if (!t || (pid != me && !process_is_child(pid))) {
        return -ESRCH;                 /* 只能動自己和自己的子行程 */
    }
    if (pgid != pid && !group_exists(pgid)) {
        return -EPERM;
    }
    t->pgid = pgid;
    return 0;
}

int32_t signal_tcsetpgrp(uint32_t pgid) {
    if (pgid == 0 || !group_exists(pgid)) {
        return -ESRCH;
    }
    foreground = pgid;
    return 0;
}
