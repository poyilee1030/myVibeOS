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

void task_switch(uint32_t *old_esp, uint32_t new_esp);   /* switch.S */

static struct task  task0;              /* pid 0：開機以來的 kernel_main，用開機堆疊（0x90000 往下）*/
static struct task *current;
static uint32_t     next_pid = 1;
static uint32_t     slice;              /* 目前的 task 還剩幾個 tick */
static volatile int need_resched;       /* IRQ0 設、irq_handler 讀 */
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
    task0.state = TASK_RUNNING;
    copy_name(task0.name, "kernel");
    task0.next  = &task0;               /* 環上只有自己 */
    task0.kstack_top = 0x90000;         /* stage2 設的開機堆疊頂 */
    current     = &task0;
    file_init(&task0);
    slice       = TASK_SLICE;
}

/* task_trampoline：每個新 task 第一次被換進來時 ret 到這裡。
 *  它是從 schedule() 裡換進來的，那時中斷是關著的（schedule 在 IRQ0 裡、或 task_yield 關了中斷），
 *  而新 task 沒有「呼叫 schedule 的那一層」可以返回、把 IF 還原——所以這裡自己 sti。 */
static void task_trampoline(void) {
    __asm__ volatile ("sti");
    current->entry();
    task_exit();
}

struct task *task_create(const char *name, void (*fn)(void)) {
    return task_spawn(name, fn, 0);
}

struct task *task_spawn(const char *name, void (*fn)(void), int joinable) {
    return task_spawn_in(name, fn, joinable, 0);
}

/* task_new：配好、填好一個 PCB 與它的堆疊，還沒上環（Step 26 起分成兩半：fork 要在上環之前改堆疊）*/
static struct task *task_new(const char *name, void (*fn)(void), int joinable, const struct user_image *u) {
    struct task *t = kmalloc(sizeof(struct task));
    uint8_t *stack = kmalloc(TASK_STACK_SIZE);
    if (!t || !stack) {
        kfree(t);
        kfree(stack);
        return 0;
    }
    copy_name(t->name, name);
    t->entry = fn;
    t->stack = stack;
    t->kstack_top = (uint32_t)(stack + TASK_STACK_SIZE);
    t->runs  = 0;
    t->exit_code = 0;
    t->joinable  = joinable;           /* 上環之前就設好：上環之後隨時可能被換進去、跑完 */
    t->vm        = u ? u->vm : 0;
    t->cr3       = u ? u->vm->pd : 0;
    t->user_eip  = u ? u->eip : 0;
    t->user_esp  = u ? u->esp : 0;
    t->waiting_on = 0;
    t->exited.head = t->exited.tail = 0;
    t->interruptible = t->has_deadline = t->timed_out = 0;
    t->pending = t->blocked = 0;
    t->restorer = 0;
    t->pgid = current->pgid;           /* 和建立它的人同一組 */
    t->cwd = current->cwd;             /* 也在同一個目錄（Step 38）。建立它的人還在那裡，所以目錄不會剛好被刪掉 */
    for (int i = 0; i < NSIG; i++) {
        t->handler[i] = SIG_DFL;
    }
    for (uint32_t i = 0; i < TASK_MAX_FILES; i++) {
        t->files[i] = 0;               /* kmalloc 的記憶體不是 0：fd 表一定要清 */
    }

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
static struct task *task_link(struct task *t) {
    uint32_t flags = irq_save();
    t->pid   = next_pid++;
    if (t->pgid == 0) {
        t->pgid = t->pid;               /* Step 28：pid 0 建立的自己當一組的第一個，例如 init 啟動的 shell */
    }
    t->state = TASK_READY;
    struct task *tail = &task0;          /* 插在環的尾巴（pid 0 的前一個）*/
    while (tail->next != &task0) {
        tail = tail->next;
    }
    t->next    = &task0;
    tail->next = t;
    irq_restore(flags);
    return t;
}

struct task *task_spawn_in(const char *name, void (*fn)(void), int joinable, const struct user_image *u) {
    struct task *t = task_new(name, fn, joinable, u);
    if (!t) {
        return 0;
    }
    file_share(t, current, 3);          /* Step 27：標準輸入、輸出、錯誤跟建立它的人一樣；其他的 fd 不給 */
    return task_link(t);
}

/* task_fork：子行程的 kernel 堆疊頂端放一份 struct regs（和父行程這次 system call 的一模一樣，只有 eax 是 0），
 *  下面是 task_switch 要 pop 的 4 個暫存器與返回位址。第一次被換進來時 ret 到 syscall_common_return：
 *  還原暫存器、iret，回到 ring 3 的同一條指令——父行程那邊回來的也是這一條。 */
void syscall_common_return(void);       /* isr_stubs.S */

struct task *task_fork(const struct regs *r, const struct user_image *u) {
    struct task *t = task_new(current->name, 0, 1, u);
    if (!t) {
        return 0;
    }
    struct regs *cr = (struct regs *)t->kstack_top - 1;
    *cr = *r;
    cr->eax = 0;
    uint32_t *sp = (uint32_t *)cr;
    *--sp = (uint32_t)syscall_common_return;
    for (int i = 0; i < 4; i++) {
        *--sp = 0;                      /* ebp、ebx、esi、edi：等一下 popa 會蓋掉 */
    }
    t->esp = (uint32_t)sp;
    t->blocked = current->blocked;     /* Step 28：怎麼處理 signal 也是父行程的一份；還沒處理的不複製 */
    t->restorer = current->restorer;
    for (int i = 0; i < NSIG; i++) {
        t->handler[i] = current->handler[i];
    }
    file_share(t, current, TASK_MAX_FILES);
    return task_link(t);
}

void task_exec(const char *name, const struct user_image *u) {
    uint32_t flags = irq_save();
    copy_name(current->name, name);
    current->vm = u->vm;
    current->cr3 = u->vm->pd;
    signal_exec(current);              /* Step 28 */
    paging_switch(current->cr3);
    irq_restore(flags);
}

/* reap：把 zombie 從環上拿掉、釋放（不包括目前的 task——它可能正是剛 exit 的那個，還站在自己的堆疊上）。
 *  在 schedule 裡呼叫，中斷關著；kmalloc / kfree 自己也會關中斷，不會在改 heap 改到一半時被打斷。 */
static void reap(void) {
    struct task *prev = &task0;
    struct task *t = task0.next;
    while (t != &task0) {
        if (t->state == TASK_ZOMBIE && t != current && !t->joinable) {   /* joinable：結束碼還沒被收走 */
            prev->next = t->next;
            file_close_all(t);         /* Step 19：被 task_kill 殺掉的不會走 task_exit，這裡補關 */
            kfree(t->stack);
            kfree(t);
            t = prev->next;
        } else {
            prev = t;
            t = t->next;
        }
    }
}

void schedule(void) {
    uint32_t flags = irq_save();
    need_resched = 0;
    slice = TASK_SLICE;
    reap();

    struct task *prev = current;
    struct task *next = prev->next;
    while (next != prev && next->state != TASK_READY) {
        next = next->next;               /* 跳過 blocked 與 zombie */
    }
    if (next == prev || next->state != TASK_READY) {
        irq_restore(flags);              /* 沒有別人可以跑：繼續跑自己 */
        return;
    }
    if (prev->state == TASK_RUNNING) {
        prev->state = TASK_READY;        /* blocked、zombie 保持原樣 */
    }
    next->state = TASK_RUNNING;
    next->runs++;
    switches++;
    current = next;
    tss_set_kernel_stack(next->kstack_top);   /* Step 14：next 若在 ring 3 被中斷，CPU 要換到 next 自己的 kernel 堆疊 */
    paging_switch(next->cr3);                 /* Step 17：next 的位址空間。kernel 的區域每一份都一樣，所以換完照樣跑得下去 */
    task_switch(&prev->esp, next->esp);
    /* prev 下一次被換回來時，從這裡接著跑：還原它自己的 IF */
    irq_restore(flags);
}

void task_yield(void) {
    schedule();
}

/* task_idle（Step 25）：pid 0 沒事做的時候。別的 task 有 READY 的就讓給它；全都睡著了才 hlt。
 *  「sti; hlt」連在一起：sti 要到下一條指令之後才生效，看完「沒有人 READY」與 hlt 之間不會漏掉叫醒別人的中斷。 */
void task_idle(void) {
    for (struct task *t = task0.next; t != &task0; t = t->next) {
        if (t->state == TASK_READY) {
            schedule();
            return;
        }
    }
    __asm__ volatile ("sti; hlt; cli");
}

void task_ready(struct task *t) {
    t->state = TASK_READY;
    need_resched = 1;                   /* irq_handler 送完 EOI 之後會看；不在中斷裡叫醒的，最晚下一個 tick */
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

void task_exit_with(int32_t code) {
    irq_save();
    current->exit_code = code;
    task_exit();
}

/* task_wait（Step 25 起睡著等：結束的那個 task 會叫醒它）：Unix 的 wait() 的簡化版。zombie 這時才真正名副其實：結束了，但 PCB 還留著，
 *  因為有人要來拿結束碼。拿走之後清掉 joinable，下一次 schedule 的 reap 就會回收它。 */
int task_wait(uint32_t pid, int32_t *code) {
    for (;;) {
        uint32_t flags = irq_save();
        struct task *t = task0.next;
        while (t != &task0 && t->pid != pid) {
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

void task_exit(void) {
    irq_save();                          /* 不還原：這個 task 不會再回來 */
    file_close_all(current);             /* Step 19：開著的檔案現在就還，不等結束碼被收走 */
    if (current->vm) {
        vm_close_files(current->vm);     /* Step 35：對到記憶體裡的也是，不然父行程 wait 之前都刪不掉 */
    }
    process_exited(current->pid);        /* Step 20：還沒結束的子行程交給 pid 0 */
    current->state = TASK_ZOMBIE;
    wake_all(&current->exited);          /* Step 25：叫醒在等它的人 */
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
    if (pid == current->pid) {
        task_exit_with(-1);
    }
    uint32_t flags = irq_save();
    int found = -1;
    for (struct task *t = task0.next; t != &task0; t = t->next) {
        if (t->pid == pid && t->state != TASK_ZOMBIE) {
            wait_remove(t);              /* Step 25：睡著的先從 wait queue 拿掉，不然 queue 會指到還掉的 PCB */
            t->state = TASK_ZOMBIE;      /* 它沒在跑（只有一顆 CPU，在跑的是我）：直接標成 zombie */
            t->exit_code = -1;           /* 被殺的結束碼（Step 15）*/
            process_exited(pid);         /* Step 20：它的子行程交給 pid 0 */
            wake_all(&t->exited);
            found = 0;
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
        if (t->pid == pid && t->state != TASK_ZOMBIE) {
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
        found |= t->cwd == dir && t->state != TASK_ZOMBIE;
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

struct task *task_current(void) { return current; }
uint32_t task_switches(void)    { return switches; }

uint32_t task_snapshot(struct task_info *out, uint32_t max) {
    uint32_t flags = irq_save();
    uint32_t n = 0;
    struct task *t = &task0;
    do {
        if (n < max) {
            out[n].pid   = t->pid;
            out[n].state = t->state;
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
    for (struct task *t = task0.next; t && t != &task0; t = t->next) {   /* Step 31：睡在哪一條都可能有期限，所以看每一個 task */
        if (t->state == TASK_BLOCKED && t->has_deadline && tick_due(t->wake_at)) {
            t->timed_out = 1;
            wait_remove(t);
            task_ready(t);
        }
    }
    if (current && slice > 0 && --slice == 0) {
        need_resched = 1;
    }
}

int sched_need_resched(void) {
    return need_resched;
}
