/* =============================================================================
 * task.c — PCB、建立與回收 task、round-robin 排程（Step 13）
 * =============================================================================
 *
 * 【所有 task 串成一個環】pid 0 → 1 → 2 → … → 回到 pid 0。schedule() 從目前的 task 往後找
 *  第一個 READY 的，換過去：大家依序輪流，這就是 round-robin。新 task 插在 pid 0 的前面
 *  （環的尾巴），所以建立的順序就是輪到的順序。
 *
 * 【新 task 的第一次】task_switch 換到一個 task 時，會 pop 4 個暫存器、再 ret。新 task 從來沒有
 *  被換下來過，所以 task_create 先在它的堆疊上「假造」一份：4 個 0，返回位址是 task_trampoline。
 *  第一次被換進來時 ret 到 trampoline：開中斷、呼叫進入函式、函式回來就 task_exit。
 *
 * 【zombie 與回收】結束的 task 還站在自己的堆疊上（task_exit → schedule → task_switch 都在用它），
 *  不能在這時候 kfree 自己的堆疊。所以只標成 ZOMBIE、換走；之後別的 task 呼叫 schedule 時，
 *  reap() 才把它從環上拿掉、釋放堆疊與 PCB。
 *
 * 【關中斷】環、current、時間片會被 IRQ0（schedule）與一般程式碼同時碰到，
 *  改它們的地方一律先關中斷（irq_save），改完再還原：單一 CPU 上，這就是鎖。
 *  Step 41 起別顆 CPU 也會來：靠的是大鎖（lock.h），在 ring 0 就拿著，所以這裡的寫法不用改。
 *  Step 43 起不拿大鎖的人也會睡、會叫醒人：環的 next、每個 task 的 state、每一條 wait queue、cpu[] 改成自己的一把鎖（ring_lock）。
 *  加進環、從環上拿掉還要拿著大鎖，所以拿著大鎖的人可以不拿 ring_lock 就沿著環讀（signal.c、ps）。
 * ========================================================================== */

#include "task.h"
#include "paging.h"
#include "heap.h"
#include "io.h"
#include "vga.h"
#include "gdt.h"
#include "file.h"
#include "process.h"
#include "pit.h"
#include "isr.h"
#include "signal.h"
#include "syscall_nr.h"
#include "vm.h"
#include "smp.h"
#include "lock.h"
#include "uaccess.h"

void task_switch(uint32_t *old_esp, uint32_t new_esp);   /* switch.S */

static struct task  task0;              /* pid 0：開機以來的 kernel_main，用開機堆疊（0x90000 往下）*/
static struct process proc0, idle_proc; /* pid 0 的，與大家的 idle 共用的（Step 49）*/
static uint32_t     next_pid = 1;

/* Step 41：每顆 CPU 一份 */
static struct {
    struct task *running;
    struct task *idle;                  /* 沒有別的可跑時跑它：第 0 顆是 pid 0，其他的是下面的 idles，不在環上 */
    uint32_t slice;                     /* running 還剩幾個 tick */
    int need_resched;                   /* 自己的 tick 或叫醒 task 的人設，中斷處理完會看 */
    int halted;                         /* 找不到事做，正要 hlt 或已經 hlt（Step 42）：有事做時先叫它 */
    uint32_t ticks;                     /* 自己的時鐘走了幾步 */
    uint32_t kicks;                     /* 收到幾次 VEC_KICK */
} cpu[MAX_CPUS];
static struct task idles[MAX_CPUS];
static struct spinlock ring_lock = { .rank = RANK_SCHED };
static const struct vm *moving;         /* 有人（拿著大鎖）正在搬這個位址空間的頁（task_stop）*/

void sched_lock(void)   { spin_lock(&ring_lock); }
void sched_unlock(void) { spin_unlock(&ring_lock); }

#define current (cpu[cpu_id()].running)   /* 只在關中斷的時候用；其他地方用 task_current() */
static uint32_t     switches;
static struct wait_queue sleepers;      /* task_sleep 的人：沒有人會來叫，只等時間到 */

static void copy_name(char *dst, const char *src) {
    uint32_t i = 0;
    while (src[i] && i < TASK_MAX_NAME - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

void task_init(void) {
    task0.pid   = 0;
    task0.proc  = &proc0;
    proc0.refs  = proc0.threads = 1;
    task0.state = TASK_RUNNING;
    copy_name(task0.name, "kernel");
    task0.next  = &task0;               /* 環上只有自己 */
    task0.kstack_top = 0x90000;         /* stage2 設的開機堆疊頂 */
    current     = &task0;
    cpu[0].idle = &task0;
    file_init(&proc0);
    cpu[0].slice = TASK_SLICE;
}

/* task_trampoline：每個新 task 第一次被換進來時 ret 到這裡。
 *  它是從 schedule() 裡換進來的，那時中斷是關著的（schedule 在 IRQ0 裡、或 task_yield 關了中斷），
 *  而新 task 沒有「呼叫 schedule 的那一層」可以返回、把 IF 還原——所以這裡自己 sti。 */
static void task_resumed(int want);

static void task_trampoline(void) {
    task_resumed(1);                     /* Step 43：kernel 的函式都假設自己拿著大鎖 */
    void (*entry)(void) = current->entry;
    __asm__ volatile ("sti");
    entry();
    task_exit();
}

struct task *task_create(const char *name, void (*fn)(void)) {
    return task_spawn(name, fn, 0);
}

struct task *task_spawn(const char *name, void (*fn)(void), int joinable) {
    return task_spawn_in(name, fn, joinable, 0, 0);
}

/* task_new：配好、填好一個 PCB 與它的堆疊，還沒上環（Step 26 起分成兩半：fork 要在上環之前改堆疊）*/
static struct task *task_new(const char *name, void (*fn)(void), int joinable, struct process *p, const struct user_image *u) {
    struct task *t = kmalloc(sizeof(struct task));
    uint8_t *stack = kmalloc(TASK_STACK_SIZE);
    struct process *own = p ? 0 : process_new(0);   /* kernel thread 自己一個行程 */
    if (!t || !stack || (!p && !own)) {
        kfree(t);
        kfree(stack);
        kfree(own);
        return 0;
    }
    copy_name(t->name, name);
    t->entry = fn;
    t->stack = stack;
    t->kstack_top = (uint32_t)(stack + TASK_STACK_SIZE);
    t->runs  = 0;
    t->exit_code = 0;
    t->cpu = 0;
    t->joinable  = joinable;           /* 上環之前就設好：上環之後隨時可能被換進去、跑完 */
    t->proc      = p ? p : own;
    t->user_eip  = u ? u->eip : 0;
    t->user_esp  = u ? u->esp : 0;
    t->waiting_on = 0;
    t->exited.head = t->exited.tail = 0;
    t->interruptible = t->has_deadline = t->timed_out = 0;
    t->blocked = 0;

    /* 假造「剛被 task_switch 換下來」的堆疊（由高往低）：返回位址、ebp、ebx、esi、edi */
    uint32_t *sp = (uint32_t *)(stack + TASK_STACK_SIZE);
    *--sp = (uint32_t)task_trampoline;  /* task_switch 最後的 ret 跳到這裡 */
    *--sp = 0;                          /* ebp */
    *--sp = 0;                          /* ebx */
    *--sp = 0;                          /* esi */
    *--sp = 0;                          /* edi ← esp 指這裡 */
    t->esp = (uint32_t)sp;
    return t;
}

/* task_link：拿 pid、標成 READY、上環。從這裡起隨時可能被換進去 */
static int wake_idle(void);

static struct task *task_link(struct task *t) {
    uint32_t flags = irq_save();
    struct process *p = t->proc;
    t->pid = next_pid++;
    p->refs++;
    p->threads++;
    if (p->pid == 0) {
        p->pid = t->pid;                /* Step 49：行程的號碼就是它第一個 task 的 */
    }
    if (p->pgid == 0) {
        p->pgid = p->pid;               /* Step 28：pid 0 建立的自己當一組的第一個，例如 init 啟動的 shell */
    }
    sched_lock();
    t->state = TASK_READY;
    struct task *tail = &task0;          /* 插在環的尾巴（pid 0 的前一個）*/
    while (tail->next != &task0) {
        tail = tail->next;
    }
    t->next    = &task0;
    tail->next = t;
    wake_idle();                         /* Step 42：有別顆閒著就請它來跑 */
    sched_unlock();
    irq_restore(flags);
    return t;
}

struct task *task_spawn_in(const char *name, void (*fn)(void), int joinable, struct process *p, const struct user_image *u) {
    struct task *t = task_new(name, fn, joinable, p, u);
    if (!t) {
        return 0;
    }
    file_share(t->proc, task_current()->proc, 3);          /* Step 27：標準輸入、輸出、錯誤跟建立它的人一樣；其他的 fd 不給 */
    return task_link(t);
}

/* task_fork：子行程的 kernel 堆疊頂端放一份 struct regs（和父行程這次 system call 的一模一樣，只有 eax 是 0），
 *  下面是 task_switch 要 pop 的 4 個暫存器與返回位址。第一次被換進來時 ret 到 fork_return，再到 syscall_common_return：
 *  還原暫存器、iret，回到 ring 3 的同一條指令——父行程那邊回來的也是這一條。 */
void fork_return(void);                 /* isr_stubs.S */

void task_fork_started(void) {          /* fork_return 呼叫：schedule 後半段該做的事，它沒有經過 */
    task_resumed(0);
}

static struct task *task_from(const struct regs *r, struct process *p) {
    struct task *me = task_current(), *t = task_new(me->name, 0, 1, p, 0);
    if (!t) {
        return 0;
    }
    struct regs *cr = (struct regs *)t->kstack_top - 1;
    *cr = *r;
    uint32_t *sp = (uint32_t *)cr;
    *--sp = (uint32_t)fork_return;
    for (int i = 0; i < 4; i++) {
        *--sp = 0;                      /* ebp、ebx、esi、edi：等一下 popa 會蓋掉 */
    }
    t->esp = (uint32_t)sp;
    t->blocked = me->blocked;
    return t;
}

struct task *task_fork(const struct regs *r, struct process *p) {
    struct task *me = task_current();
    struct regs child = *r;
    child.eax = 0;
    struct task *t = task_from(&child, p);
    if (!t) {
        return 0;
    }
    p->restorer = me->proc->restorer;   /* Step 28：怎麼處理 signal 也是父行程的一份；還沒處理的不複製 */
    for (int i = 0; i < NSIG; i++) {
        p->handler[i] = me->proc->handler[i];
    }
    file_share(p, me->proc, TASK_MAX_FILES);
    return task_link(t);
}

/* task_thread（Step 49）：和 fork 幾乎一樣，差別是不用新的行程：同一份位址空間、同一張 fd 表，什麼都不用抄。
 *  它從 fn 開始、不是從 system call 之後接著跑，所以現場是新做的；參數與返回位址照 C 的約定放在它自己的堆疊上。
 *  返回位址是 0：fn 不能 return，要自己呼叫 thread_exit（user/thread.c 替大家做這件事）*/
int32_t task_thread(uint32_t fn, uint32_t arg, uint32_t top) {
    struct process *p = task_current()->proc;
    uint32_t words[2] = { 0, arg }, sp = ((top - 4) & ~15u) - 4;   /* 進入函式時 esp + 4 是 16 的倍數（ABI）*/
    if (!p->vm) {
        return -EINVAL;
    }
    if (copy_to_user(sp, words, sizeof words) != 0) {
        return -EFAULT;
    }
    if (p->refs - 1 >= THREAD_MAX) {     /* refs 多的那一個是行程表的。抄的時候可能睡過，所以抄完才數 */
        return -EAGAIN;
    }
    struct regs r = { .gs = 0x23, .fs = 0x23, .es = 0x23, .ds = 0x23, .eip = fn, .cs = 0x1B, .eflags = 0x202, .useresp = sp, .ss = 0x23 };
    struct task *t = task_from(&r, p);
    return t ? (int32_t)task_link(t)->pid : -ENOMEM;
}

void task_exec(const char *name, const struct user_image *u) {
    uint32_t flags = irq_save();
    copy_name(current->name, name);
    current->proc->vm = u->vm;
    signal_exec(current);              /* Step 28 */
    paging_switch(u->vm->pd);
    irq_restore(flags);
}

/* task_reap：把 zombie 從環上拿掉、釋放（不包括目前的 task——它可能正是剛 exit 的那個，還站在自己的堆疊上）。
 *  別顆 CPU 上剛 exit 的不用擔心：它換到別的堆疊之前都拿著大鎖，那段時間這裡進不來（Step 41）。
 *  在 schedule 裡呼叫，中斷關著，要拿著大鎖（heap、開檔物件都是它保護的）。 */
void task_reap(void) {
    while (klock_mine()) {
        sched_lock();
        struct task *prev = &task0, *t = task0.next;
        while (t != &task0 && !(t->state == TASK_ZOMBIE && t != current && !t->joinable)) {   /* joinable：結束碼還沒被收走 */
            prev = t;
            t = t->next;
        }
        if (t != &task0) {
            prev->next = t->next;
        }
        sched_unlock();
        if (t == &task0) {
            return;
        }
        process_put(t->proc);      /* Step 19：被 task_kill 殺掉的不會走 task_exit，檔案在這裡才關。會叫醒 pipe 另一端的人，所以手上不能有 ring_lock */
        kfree(t->stack);
        kfree(t);
    }
}

/* elsewhere（Step 49）：這個行程有一條正在別顆上跑。那時它的其他條先不跑：#PF、sbrk 與 pipe 不拿大鎖，靠的是「自己的位址空間只有自己在用」*/
static int elsewhere(const struct task *t, uint32_t n) {
    for (uint32_t i = 0; t->proc->threads > 1 && i < MAX_CPUS; i++) {
        if (i != n && cpu[i].running && cpu[i].running->proc == t->proc) return 1;
    }
    return 0;
}

/* pick（Step 41）：第 n 顆 CPU 的下一個。從 prev 的下一個找起；prev 不在環上（是 idle）就從頭。沒有回 0。
 *  正在別顆上跑的是 RUNNING，不會挑到。pid 0 只在第 0 顆上跑：它就是那一顆的 idle，讓別顆拿走的話，第 0 顆沒事做時就沒有東西可以跑 */
static struct task *pick(uint32_t n, struct task *prev) {
    struct task *first = prev->next ? prev->next : &task0, *t = first;
    do {
        if (t->state == TASK_READY && (t != &task0 || n == 0) && !elsewhere(t, n)) {
            return t;                    /* blocked、zombie 與正在跑的都跳過 */
        }
        t = t->next;
    } while (t != first);
    return 0;
}

/* sched_switch（Step 43）：拿著 ring_lock 進來，回來時已經放掉。睡下去的人先在同一把鎖裡把自己排進 wait queue、標成 BLOCKED，
 *  所以叫醒他的人要嘛還看不到他，要嘛看到時他已經換走了，不會在他的堆疊還有人站著的時候就把他交給別顆 */
void sched_switch(void) {
    uint32_t n = cpu_id();
    int want = klock_mine();             /* 走的時候有沒有拿著大鎖：放在自己的堆疊上，回來時照這個還原 */
    cpu[n].need_resched = 0;
    cpu[n].halted = 0;
    cpu[n].slice = TASK_SLICE;

    struct task *prev = current, *next = pick(n, prev);
    if (!next) {
        if (prev->state == TASK_RUNNING || prev == cpu[n].idle || n == 0) {
            sched_unlock();              /* 沒有別人可以跑：繼續跑自己。第 0 顆的 idle 是 pid 0，在環上：找不到它是出了事，task_exit 會說 */
            return;
        }
        next = cpu[n].idle;              /* 自己睡著或結束了，又沒有別人：換回這一顆的 idle */
    }
    if (prev->state == TASK_RUNNING) {
        prev->state = TASK_READY;        /* blocked、zombie 保持原樣 */
    }
    next->state = TASK_RUNNING;
    next->cpu = n;
    next->runs++;
    switches++;
    cpu[n].running = next;
    tss_set_kernel_stack(next->kstack_top);   /* Step 14：next 若在 ring 3 被中斷，CPU 要換到 next 自己的 kernel 堆疊 */
    paging_switch(task_pd(next));             /* Step 17：next 的位址空間。kernel 的區域每一份都一樣，所以換完照樣跑得下去 */
    task_switch(&prev->esp, next->esp);
    task_resumed(want);                       /* prev 下一次被換回來時，從這裡接著跑 */
}

/* task_resumed（Step 43）：剛被換進來的 task 做的第一件事。放掉上一個 task 替我們拿著的 ring_lock；
 *  這一顆 CPU 手上的大鎖是上一個 task 留下來的，和自己走的時候一不一樣，補拿或放掉。
 *  如果有人正在搬我們的頁：他看的時候我們還沒在跑，所以沒有叫我們停。等他放掉大鎖再往下走 */
static void task_resumed(int want) {
    int wait = moving && task_vm(current) == moving;
    sched_unlock();
    if (want || wait) {
        klock_need();
    }
    if (wait) {
        paging_flush();
    }
    if (!want && klock_mine()) {
        klock_release();
    }
}

void schedule(void) {
    uint32_t flags = irq_save();
    task_reap();
    sched_lock();
    sched_switch();
    irq_restore(flags);                  /* 還原它自己的 IF */
}

void task_yield(void) {
    schedule();
}

/* wake_idle（Step 42）：有一個 task 可以跑了，找一顆閒著的來跑它；自己閒著就自己（在它的中斷裡呼叫的，處理完就會看到），不然送一個中斷叫醒別顆。
 *  大家都忙回 0。叫過的先記成不閒：接著又有人可以跑時，才會叫下一顆。
 *  被叫醒的不一定還看得到那個 task（可能先被別顆挑走了）：找不到就再睡 */
static int wake_idle(void) {
    uint32_t me = cpu_id(), all = smp_count();
    for (uint32_t i = 0; i < all; i++) {
        uint32_t n = me + i < all ? me + i : me + i - all;
        if (cpu[n].halted) {
            cpu[n].halted = 0;
            cpu[n].need_resched = 1;
            if (n != me) {
                smp_kick(n);
            }
            return 1;
        }
    }
    return 0;
}

/* task_idle（Step 25）：沒事做的時候。別的 task 有 READY 的就讓給它；沒有才 hlt。pid 0 與每一顆的 idle 都用它（Step 42）。
 *  看完「沒有人 READY」到 hlt 之間不會漏掉叫醒的中斷：看的時候拿著 ring_lock，halted 設好了才放；放掉之後送來的，cpu_idle 的「sti; hlt」連在一起，一 hlt 就會被它叫醒 */
void task_idle(void) {
    uint32_t n = cpu_id();
    sched_lock();
    if (pick(n, current)) {
        sched_unlock();
        schedule();
        return;
    }
    cpu[n].halted = 1;
    sched_unlock();
    cpu_idle();                         /* Step 41：hlt 的時候要放掉大鎖 */
    cpu[n].halted = 0;
}

/* task_cpu_loop（Step 41）：其他 CPU 的 idle */
void task_cpu_loop(uint32_t kstack_top) {
    uint32_t n = cpu_id();
    copy_name(idles[n].name, "idle");
    idles[n].state = TASK_RUNNING;
    idles[n].cpu = n;
    idles[n].proc = &idle_proc;
    idles[n].kstack_top = kstack_top;
    cpu[n].idle = cpu[n].running = &idles[n];
    for (;;) {
        task_idle();
    }
}

/* task_stop（Step 42）：要改 vm 的 page table。它的行程正在別顆上跑的話，讓那一顆停在大鎖外面，直到我們放掉大鎖。
 *  Step 43：不拿大鎖也能換 task，所以看的時候沒在跑，不代表等一下也沒有。記下 moving，之後才被換進來的會在 task_resumed 等。
 *  vm = 0：搬完了 */
void task_stop(const struct vm *vm) {
    uint32_t on = 0;
    sched_lock();
    moving = vm;
    for (uint32_t n = 0; vm && n < MAX_CPUS; n++) {
        if (n != cpu_id() && cpu[n].running && task_vm(cpu[n].running) == vm) {
            on |= 1u << n;
        }
    }
    sched_unlock();
    for (uint32_t n = 0; on >> n; n++) {
        if (on >> n & 1) {
            klock_stop(n);
        }
    }
}

/* 拿著 ring_lock：沒拿的話，t 可能還沒換走（堆疊上還有人），也可能兩顆同時在叫醒它。這種錯很難撞到，所以每次都查 */
void task_ready(struct task *t) {
    if (ring_lock.cpu != cpu_id() + 1) {
        spin_unlock(&ring_lock);         /* 它會說是哪一種錯，然後停機 */
    }
    t->state = TASK_READY;
    if (!wake_idle()) {
        cpu[cpu_id()].need_resched = 1;             /* 大家都忙：這一顆盡快重排（irq_handler 送完 EOI 之後會看；不在中斷裡叫醒的，最晚下一個 tick）*/
    }
}

/* task_sleep：睡在一條沒有人會來叫的 queue 上，直到期限（Step 31 起和 sleep_on_until 是同一套）。
 *  迴圈是給 pid 0 的（它不睡，task_idle 一有中斷就回來）；別的 task 醒來就是時間到，或收到 signal。 */
int task_sleep(uint32_t ticks) {
    uint32_t flags = irq_save(), until = pit_ticks() + ticks;
    int e = 0;
    while (e == 0) {
        e = sleep_on_until(&sleepers, until);
    }
    irq_restore(flags);
    return e == -ETIMEDOUT ? 0 : e;
}

void task_end_others(struct task *stays) {
    struct process *p = current->proc;
    p->ending = 1;
    p->stays = stays;
    sched_lock();
    for (struct task *t = task0.next; t != &task0; t = t->next) {
        if (t->proc == p && t != current && t->state == TASK_BLOCKED && t->interruptible) {
            wait_remove(t);              /* 醒來會看到 signal_pending 是真的，一路返回到門口（signal_deliver）*/
            task_ready(t);
        }
    }
    sched_unlock();
}

/* Step 49：別條可能睡在 pipe 上、可能拿著 mutex，不能直接把它們拿掉。和 signal 一樣：記下來，讓它們自己走出去 */
void task_exit_with(int32_t code) {
    irq_save();
    klock_assert("task_exit");           /* Step 43：從環上收掉、交出子行程，都是大鎖保護的 */
    current->exit_code = code;
    if (!current->proc->ending || current->proc->stays) {   /* 已經有人說過要結束的話，結束碼用他的 */
        current->proc->exit_code = code;
        task_end_others(0);
    }
    task_exit();
}

/* 環上自己這個行程的、結束了的每一條：沒有人會來收了 */
void task_release(struct process *p) {
    for (struct task *t = task0.next; t != &task0; t = t->next) {
        if (t->proc == p && t->state == TASK_ZOMBIE) t->joinable = 0;
    }
}

/* task_wait（Step 25 起睡著等：結束的那個 task 會叫醒它）：Unix 的 wait() 的簡化版。zombie 這時才真正名副其實：結束了，但 PCB 還留著，
 *  因為有人要來拿結束碼。拿走之後清掉 joinable，下一次 schedule 的 reap 就會回收它。 */
static int collect(struct process *p, uint32_t pid, int32_t *code) {
    for (;;) {
        uint32_t flags = irq_save();
        struct task *t = task0.next;
        while (t != &task0 && !(t->pid == pid && (!p || (t->proc == p && t->joinable)))) {
            t = t->next;
        }
        if (t == &task0) {
            irq_restore(flags);
            return -1;                   /* 沒有這個 pid（或已經被回收了）*/
        }
        if (t->state == TASK_ZOMBIE) {
            *code = t->exit_code;
            t->joinable = 0;
            irq_restore(flags);
            return 0;
        }
        int e = sleep_on_intr(&t->exited);   /* 還沒結束：睡在它的 PCB 上，task_exit 會叫醒。醒來從頭找起：t 可能已經被回收 */
        irq_restore(flags);
        if (e) {
            return e;                    /* Step 28：收到 signal。子行程還在，下一次 wait 照樣等得到 */
        }
    }
}

int task_wait(uint32_t pid, int32_t *code) {
    return collect(0, pid, code);
}

int task_join(uint32_t tid, int32_t *value) {
    struct task *me = task_current();
    int e = tid == me->pid ? -EINVAL : collect(me->proc, tid, value);   /* 等自己：永遠等不到 */
    if (e == 0) {
        uint32_t flags = irq_save();
        task_reap();                     /* 現在就還它的 PCB 與 kernel 堆疊，馬上再開一條才不會說「太多了」 */
        irq_restore(flags);
    }
    return e == -1 ? -ESRCH : e;
}

void task_exit(void) {
    irq_save();                          /* 不還原：這個 task 不會再回來 */
    struct process *p = current->proc;
    if (--p->threads == 0) {             /* Step 49：最後一條走的人收拾。在那之前別條可能還在用 */
        file_close_all(p);               /* Step 19：開著的檔案現在就還，不等結束碼被收走 */
        if (p->vm) {
            vm_close_files(p->vm);       /* Step 35：對到記憶體裡的也是，不然父行程 wait 之前都刪不掉 */
        }
        process_exited(p->pid);          /* Step 20：還沒結束的子行程交給 pid 0 */
    } else if (p->pending) {
        signal_pass(current);            /* 剛才送來的時候以為我會走到門口，所以沒有叫醒別人：現在叫 */
    }
    current->state = TASK_ZOMBIE;
    wake_all(&current->exited);          /* Step 25：叫醒在等它的人 */
    wake_all(&p->exited);                /* 等整個行程的人，與 exec 時等別條走完的那一條；醒來自己看條件 */
    schedule();
    /* 走到這裡表示 schedule 找不到任何 READY 的 task（pid 0 不會 exit，正常不會發生）：
     * 印出來再停，不要關著中斷默默 hlt，否則整台機器靜悄悄地卡住 */
    vga_write("task_exit: PANIC: no task left to run\n");
    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

/* task_kill 只給開機測試用（Step 25 起要注意）：立刻把別的 task 變成 zombie，不管它在 kernel 裡做到哪裡。
 *  睡著的會先從 wait queue 拿掉；但拿著 mutex 的、或剛被叫醒還沒跑到的，殺了之後鎖不會放、叫醒也不會轉給下一個。
 *  使用者程式互殺用 signal（signal.c，Step 28）：等它回到 ring 3 的門口，自己走出去。 */
int task_kill(uint32_t pid) {
    if (pid == 0) {
        return -1;                       /* kernel 自己不能殺 */
    }
    if (pid == task_current()->pid) {
        task_exit_with(-1);
    }
    uint32_t flags = irq_save();
    int found = -1;
    for (struct task *t = task0.next; t != &task0; t = t->next) {
        sched_lock();
        if (t->pid == pid && t->state != TASK_ZOMBIE && t->state != TASK_RUNNING) {   /* RUNNING：正在別顆 CPU 上跑，現在殺掉的話 reap 會還掉它腳下的堆疊（Step 41）*/
            wait_remove(t);              /* Step 25：睡著的先從 wait queue 拿掉，不然 queue 會指到還掉的 PCB */
            t->state = TASK_ZOMBIE;      /* 它沒在跑：直接標成 zombie */
            t->exit_code = -1;           /* 被殺的結束碼（Step 15）*/
            sched_unlock();
            t->proc->threads--;
            t->proc->exit_code = -1;
            process_exited(pid);         /* Step 20：它的子行程交給 pid 0 */
            wake_all(&t->proc->exited);
            wake_all(&t->exited);
            found = 0;
        } else {
            sched_unlock();
        }
    }
    irq_restore(flags);
    return found;
}

int task_alive(uint32_t pid) {
    uint32_t flags = irq_save();
    int alive = 0;
    struct task *t = &task0;
    do {
        if ((t->pid == pid || t->proc->pid == pid) && t->state != TASK_ZOMBIE) {   /* Step 49：第一條走了，行程還在 */
            alive = 1;
        }
        t = t->next;
    } while (t != &task0);
    irq_restore(flags);
    return alive;
}

int task_in_dir(uint16_t dir) {
    uint32_t flags = irq_save();
    int found = 0;
    struct task *t = &task0;
    do {
        found |= t->proc->cwd == dir && t->state != TASK_ZOMBIE;
        t = t->next;
    } while (t != &task0);
    irq_restore(flags);
    return found;
}

uint32_t task_count(void) {
    uint32_t flags = irq_save();
    uint32_t n = 0;
    struct task *t = &task0;
    do {
        n++;
        t = t->next;
    } while (t != &task0);
    irq_restore(flags);
    return n;
}

struct task *task_current(void) {
    uint32_t flags = irq_save();         /* 問「第幾顆」與讀那一格之間不能被換走 */
    struct task *t = current;
    irq_restore(flags);
    return t;
}

struct task *task_first(void) {
    return &task0;
}

uint32_t task_switches(void)    { return switches; }

uint32_t task_snapshot(struct task_info *out, uint32_t max) {
    uint32_t flags = irq_save();
    uint32_t n = 0;
    struct task *t = &task0;
    do {
        if (n < max) {
            out[n].pid   = t->proc->pid;
            out[n].tid   = t->pid;
            out[n].state = t->state;
            out[n].cpu   = t->cpu;
            copy_name(out[n].name, t->name);
            n++;
        }
        t = t->next;
    } while (t != &task0);
    irq_restore(flags);
    return n;
}

const char *task_state_name(enum task_state s) {
    switch (s) {
    case TASK_RUNNING: return "running";
    case TASK_READY:   return "ready";
    case TASK_BLOCKED: return "blocked";
    case TASK_ZOMBIE:  return "zombie";
    }
    return "?";
}

/* sched_tick：IRQ0 裡、送 EOI 之前呼叫。只叫醒時間到的、扣時間片、做記號；真正換 task 由 irq_handler 在 EOI 之後做 */
void sched_tick(void) {
    sched_lock();
    for (struct task *t = task0.next; t && t != &task0; t = t->next) {   /* Step 31：睡在哪一條都可能有期限，所以看每一個 task */
        if (t->state == TASK_BLOCKED && t->has_deadline && tick_due(t->wake_at)) {
            t->timed_out = 1;
            wait_remove(t);
            task_ready(t);
        }
    }
    sched_unlock();
    sched_slice();
}

/* sched_slice（Step 42）：這一顆自己的時鐘走了一步。第 0 顆由 IRQ0 走，其他的由自己的 local APIC timer 走 */
void sched_slice(void) {
    uint32_t n = cpu_id();
    cpu[n].ticks++;
    if (cpu[n].running && cpu[n].slice > 0 && --cpu[n].slice == 0) {
        cpu[n].need_resched = 1;
    }
}

void sched_kicked(void) {
    cpu[cpu_id()].kicks++;
}

int task_cpu_halted(uint32_t n) {
    return cpu[n].halted;
}

uint32_t task_cpu_kicks(uint32_t n) {
    return cpu[n].kicks;
}

uint32_t task_cpu_ticks(uint32_t n) {
    return cpu[n].ticks;
}

int sched_need_resched(void) {
    return cpu[cpu_id()].need_resched;
}
