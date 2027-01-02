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
    return must_leave(t) || (t->proc->pending & ~t->blocked) != 0;
}

/* 送給行程，由其中一個 task 去處理（Step 49）。有人醒著就等他自己走到門口；大家都睡著才叫醒一個，叫醒全部的話，還沒有人處理之前，醒來的都會白白回 -EINTR。
 *  「醒著」的那個可能正要睡下去：他睡之前會先看一次（wait.c），看得到剛記下的這一個 */
static void find_someone(const struct process *p, int sig, const struct task *leaving) {
    struct task *sleeper = 0;
    for (struct task *t = task_first()->next; t != task_first(); t = t->next) {
        if (t->proc != p || t == leaving || t->state == TASK_ZOMBIE || (t->blocked & BIT(sig))) {
            continue;
        }
        if (t->state != TASK_BLOCKED || !t->interruptible) {
            return;                    /* 醒著 */
        }
        sleeper = sleeper ? sleeper : t;
    }
    if (sleeper) {
        wait_remove(sleeper);
        task_ready(sleeper);
    }
}

void signal_send(struct process *p, int sig) {
    uint32_t flags = irq_save();
    sched_lock();                      /* Step 43：和「看有沒有、再睡下去」（wait.c）用同一把，中間插不進來 */
    if (p->handler[sig] != SIG_IGN) {  /* 忽略的連記都不記，也不把它吵醒 */
        p->pending |= BIT(sig);
        find_someone(p, sig, 0);
    }
    sched_unlock();
    irq_restore(flags);
}

/* 這一條要結束了，不會再走到門口。送 signal 的人可能正是看到它醒著，才沒有叫醒別人：換它去叫 */
void signal_pass(const struct task *leaving) {
    uint32_t flags = irq_save();
    sched_lock();
    for (int sig = 1; sig < NSIG; sig++) {
        if (leaving->proc->pending & BIT(sig)) find_someone(leaving->proc, sig, leaving);
    }
    sched_unlock();
    irq_restore(flags);
}

/* 收得到 signal 的只有使用者行程，都在行程表裡；pid 0 與 kernel thread 沒有「回 ring 3 的門口」。中斷要關著 */
static struct process *find(uint32_t pid) {
    for (uint32_t i = 0; i < MAX_PROCS; i++) {
        struct process *p = process_at(i);
        if (p && p->pid == pid && pid) return p;
    }
    return 0;
}

/* 還有沒有人在這一組（結束了、還沒被 wait 的也算：管線的第一段可能先走）*/
static int group_exists(uint32_t pgid) {
    for (uint32_t i = 0; i < MAX_PROCS; i++) {
        if (process_at(i) && process_at(i)->pgid == pgid) return 1;
    }
    return 0;
}

void signal_foreground(int sig) {
    uint32_t flags = irq_save();
    for (uint32_t i = 0; i < MAX_PROCS; i++) {
        struct process *p = process_at(i);
        if (foreground && p && p->pgid == foreground && p->threads) {
            signal_send(p, sig);
        }
    }
    irq_restore(flags);
}

int32_t signal_kill(uint32_t pid, int sig) {
    if (!valid(sig)) {
        return -EINVAL;
    }
    struct process *p = find(pid);
    if (!p || !p->threads) {
        return !p && task_alive(pid) ? -EPERM : -ESRCH;   /* 有這個號碼，但不是使用者行程 */
    }
    signal_send(p, sig);               /* 送給自己也一樣：這個 system call 回去的時候就處理 */
    return 0;
}

int32_t signal_set(int sig, uint32_t handler, uint32_t restorer) {
    if (!valid(sig) || sig == SIGKILL) {
        return -EINVAL;
    }
    struct process *p = task_current()->proc;
    p->handler[sig] = handler;         /* 位址不檢查：指錯的話，跳過去的時候在 ring 3 #PF，只害到自己 */
    p->restorer = restorer;
    if (handler == SIG_IGN) {
        sched_lock();
        p->pending &= ~BIT(sig);
        sched_unlock();
    }
    return 0;
}

void signal_exec(struct task *t) {
    for (int sig = 0; sig < NSIG; sig++) {
        if (t->proc->handler[sig] != SIG_IGN) t->proc->handler[sig] = SIG_DFL;
    }
    t->blocked = 0;
}

/* 框架放不下、或拿不回來：使用者的堆疊壞了。沒有辦法告訴它，只能結束（和 #PF 一樣 -1）*/
static void bad_stack(void) {
    vga_write("signal: pid ");
    print_dec(task_current()->proc->pid);
    vga_write(" has no usable stack, killed\n");
    task_exit_with(-1);
}

void signal_deliver(struct regs *r) {
    struct task *t = task_current();
    struct process *p = t->proc;
    if ((r->cs & 3) != 3 || !signal_pending(t)) {
        return;                        /* 回 ring 0：kernel 做到一半，等它做完 */
    }
    klock_need();                      /* Step 43：有的 system call 沒有拿大鎖就進來了 */
    if (must_leave(t)) {
        task_exit();                   /* Step 49：別條說整個行程不做了。結束碼它已經寫好了 */
    }
    sched_lock();                      /* Step 50：別條可能正在送（SIGPIPE 不拿大鎖），或等大鎖的時候別條先拿走了 */
    uint32_t ready = p->pending & ~t->blocked;
    int sig = SIGKILL;
    if (!ready) {
        sched_unlock();
        return;
    }
    if (!(ready & BIT(SIGKILL))) {
        for (sig = 1; !(ready & BIT(sig)); sig++) {
        }
    }
    p->pending &= ~BIT(sig);
    sched_unlock();
    if (p->handler[sig] == SIG_DFL) {
        task_exit_with(128 + sig);     /* 自己走出去：fd 當場關掉，pipe 的另一端馬上知道 */
    }

    struct sigframe f = { p->restorer, (uint32_t)sig, *r, t->blocked };
    uint32_t sp = ((r->useresp - sizeof f) & ~15u) - 4;   /* 進入函式時 esp + 4 是 16 的倍數（ABI）*/
    f.regs.esp = f.regs.int_no = f.regs.err_code = 0;   /* pusha 存的 esp 是 kernel 堆疊的位址：不給使用者看，回來也用不到 */
    if (copy_to_user(sp, &f, sizeof f) != 0) {
        bad_stack();
    }
    t->blocked |= BIT(sig);            /* 處理完之前，同一個先等著 */
    r->useresp = sp;
    r->eip = p->handler[sig];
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
    uint32_t me = task_current()->proc->pid;
    pid = pid ? pid : me;
    pgid = pgid ? pgid : pid;
    struct process *p = find(pid);
    if (!p || (pid != me && !process_is_child(pid))) {
        return -ESRCH;                 /* 只能動自己和自己的子行程 */
    }
    if (pgid != pid && !group_exists(pgid)) {
        return -EPERM;
    }
    p->pgid = pgid;
    return 0;
}

int32_t signal_tcsetpgrp(uint32_t pgid) {
    if (pgid == 0 || !group_exists(pgid)) {
        return -ESRCH;
    }
    foreground = pgid;
    return 0;
}
