/* =============================================================================
 * wait.c — wait queue、mutex、semaphore（Step 25）
 * =============================================================================
 *
 * 【睡著】狀態改成 TASK_BLOCKED、掛上 queue、schedule()。schedule 只挑 READY 的，所以它不會再被換進來，
 *  直到有人把它改回 READY。
 *
 * 【叫醒】只是從 queue 拿掉、改成 READY、設「需要重排」。不在這裡直接換過去：叫醒的人常常是中斷 handler，
 *  EOI 還沒送（Step 13：要等 irq_handler 送完 EOI 才能換 task）。
 *
 * 【lost wakeup】檢查條件與睡下去之間如果有空隙，叫醒剛好落在中間：那時 queue 上沒有人，叫醒的人什麼都沒做，
 *  接著這個 task 才睡下去，再也沒有人叫它。單一 CPU 上把兩件事放在同一段關中斷裡就沒有空隙。
 *  換走之後中斷不會一直關著：換進來的那個 task 會還原它自己的 IF。
 *
 * 【pid 0 不睡】schedule 靠「pid 0 永遠可以跑」才一定找得到下一個（別人全都睡著時就是它）。
 *  pid 0 呼叫 sleep_on 時改成 task_idle：讓給別人，沒有別人才 hlt。回來之後條件可能還沒成立——
 *  呼叫者反正都是 while，再看一次就好。
 * ========================================================================== */

#include "wait.h"
#include "task.h"
#include "io.h"
#include "lock.h"
#include "screen.h"
#include "vga.h"
#include "signal.h"
#include "syscall_nr.h"
#include "pit.h"

/* sleep_queued：排進 q、睡下去。intr = 1：先看有沒有 signal，有就不睡。
 *  l（Step 43）：保護「我在等的那件事」的鎖，呼叫的人拿著。排好隊了才放掉它；回來時沒有拿著，要再看那件事就再拿一次。
 *  叫醒的人要先拿到 l 才改得了那件事，所以他改的時候，我們一定已經在 queue 上：Step 25 的 lost wakeup 換成鎖，道理一樣。
 *  l = 0：那件事是大鎖保護的，sched_switch 換走之後才會放掉它 */
static void sleep_queued(struct wait_queue *q, struct spinlock *l, int intr) {
    struct task *t = task_current();
    if (!l) task_reap();               /* 還拿著大鎖：順便收掉結束了的 */
    if (t->pid == 0) {
        if (l) spin_unlock(l);
        task_idle();
        return;
    }
    sched_lock();
    if (intr && signal_pending(t)) {
        sched_unlock();
        if (l) spin_unlock(l);
        return;
    }
    t->wait_next  = 0;
    t->waiting_on = q;
    t->interruptible = intr;
    if (q->tail) {
        q->tail->wait_next = t;
    } else {
        q->head = t;
    }
    q->tail  = t;
    t->state = TASK_BLOCKED;
    if (l) spin_unlock(l);
    sched_switch();                    /* 被叫醒、又輪到它的時候，從這裡接著跑 */
}

void sleep_on(struct wait_queue *q) {
    sleep_queued(q, 0, 0);
}

/* Step 28：睡下去之前先看一次：signal 可能剛好在這之前到，那時還沒睡著，沒有人會來叫醒它 */
int sleep_on_intr(struct wait_queue *q) {
    return sleep_on_lock(q, 0);
}

int sleep_on_lock(struct wait_queue *q, struct spinlock *l) {
    struct task *t = task_current();
    sleep_queued(q, l, 1);
    t->interruptible = 0;
    return signal_pending(t) ? -EINTR : 0;
}

/* Step 31：等一件可能永遠不會發生的事。期限是「哪一個 tick」，不是「再等多久」：呼叫者都寫成迴圈，
 *  用多久的話，每醒來一次就重新算起，一直被吵醒的人就永遠等不完。
 *  被叫醒與時間到可能在同一個 tick：先做的那一個把它從 queue 拿掉，後面那一個就看不到它了，所以不會兩個都算。 */
int sleep_on_until(struct wait_queue *q, uint32_t tick) {
    return sleep_on_lock_until(q, 0, tick);
}

int sleep_on_lock_until(struct wait_queue *q, struct spinlock *l, uint32_t tick) {
    struct task *t = task_current();
    if (tick_due(tick)) {
        if (l) spin_unlock(l);
        return -ETIMEDOUT;             /* 已經過了：不睡。pid 0 也靠這一行知道時間到（它不會真的睡）*/
    }
    t->wake_at = tick;
    t->timed_out = 0;
    t->has_deadline = 1;
    int e = sleep_on_lock(q, l);
    t->has_deadline = 0;
    return e ? e : t->timed_out ? -ETIMEDOUT : 0;
}

void wait_remove(struct task *t) {
    struct wait_queue *q = t->waiting_on;
    if (!q) {
        return;
    }
    struct task *prev = 0;
    for (struct task *x = q->head; x != t; x = x->wait_next) {
        prev = x;
    }
    if (prev) {
        prev->wait_next = t->wait_next;
    } else {
        q->head = t->wait_next;
    }
    if (q->tail == t) {
        q->tail = prev;
    }
    t->waiting_on = 0;
}

/* 沒有人在等就不用拿 ring_lock。會不會剛好有人正要排進來？呼叫的人是先拿著那把鎖改了那件事，才來叫醒的：
 *  在那之前看過那件事的人，放掉鎖的時候已經排好了；在那之後才看的人，看到的是新的，不會睡 */
static void wake(struct wait_queue *q, int all) {
    if (!q->head) {
        return;
    }
    uint32_t flags = irq_save();
    sched_lock();
    while (q->head) {
        struct task *t = q->head;
        wait_remove(t);
        task_ready(t);
        if (!all) break;
    }
    sched_unlock();
    irq_restore(flags);
}

void wake_one(struct wait_queue *q) {
    wake(q, 0);
}

void wake_all(struct wait_queue *q) {
    wake(q, 1);
}

/* 叫醒 q 上、同一個行程裡等 futex 這個位址的，最多 n 個（Step 51）。同一條上可能有等別的位址的人，不能吵醒他們 */
int wake_some(struct wait_queue *q, unsigned futex, unsigned n) {
    unsigned woken = 0;
    sched_lock();
    for (struct task *t = q->head, *next; t && woken < n; t = next) {
        next = t->wait_next;           /* 拿掉之後就看不到下一個了 */
        if (t->futex == futex && t->proc == task_current()->proc) {
            wait_remove(t);
            t->futex = 0;              /* 是被叫醒的，不是 signal（futex_wait 看這個）*/
            task_ready(t);
            woken++;
        }
    }
    sched_unlock();
    return (int)woken;
}

/* 用錯了鎖：印出來再停。默默放過的話，要很久以後才在別的地方看到壞掉的資料或卡住的機器 */
static void mutex_panic(const char *why) {
    screen_halt();                     /* Step 52：圖形模式時看不到字 */
    vga_write("mutex: PANIC: ");
    vga_write(why);
    for (;;) __asm__ volatile ("cli; hlt");
}

void mutex_lock(struct mutex *m) {
    uint32_t flags = irq_save();
    klock_assert("mutex");             /* owner 是大鎖保護的 */
    if (m->owner == task_current()) {  /* 自己等自己放：永遠等不到 */
        mutex_panic("locked twice by the same task\n");
    }
    while (m->owner) {
        m->waits++;
        sleep_on(&m->q);
    }
    m->owner = task_current();
    irq_restore(flags);
}

void mutex_unlock(struct mutex *m) {
    uint32_t flags = irq_save();
    if (m->owner != task_current()) {
        mutex_panic("unlocked by a task that does not hold it\n");
    }
    m->owner = 0;
    wake_one(&m->q);                   /* 醒來的人自己再搶一次：中間可能被別人先拿走，所以上面是 while */
    irq_restore(flags);
}

void sem_down(struct semaphore *s) {
    uint32_t flags = irq_save();
    while (s->count == 0) {
        sleep_on(&s->q);
    }
    s->count--;
    irq_restore(flags);
}

void sem_up(struct semaphore *s) {
    uint32_t flags = irq_save();
    s->count++;
    wake_one(&s->q);
    irq_restore(flags);
}
