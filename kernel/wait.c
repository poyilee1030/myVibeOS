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
#include "vga.h"
#include "signal.h"
#include "syscall_nr.h"
#include "pit.h"

void sleep_on(struct wait_queue *q) {
    struct task *t = task_current();
    if (t->pid == 0) {
        task_idle();
        return;
    }
    t->wait_next  = 0;
    t->waiting_on = q;
    if (q->tail) {
        q->tail->wait_next = t;
    } else {
        q->head = t;
    }
    q->tail  = t;
    t->state = TASK_BLOCKED;
    schedule();                        /* 被叫醒、又輪到它的時候，從這裡接著跑 */
}

/* Step 28：睡下去之前先看一次：signal 可能剛好在這之前到，那時還沒睡著，沒有人會來叫醒它。
 *  看完到睡著之間中斷是關著的（呼叫者的責任，和 sleep_on 一樣），沒有空隙 */
int sleep_on_intr(struct wait_queue *q) {
    struct task *t = task_current();
    if (!signal_pending(t)) {
        t->interruptible = 1;
        sleep_on(q);
        t->interruptible = 0;
    }
    return signal_pending(t) ? -EINTR : 0;
}

/* Step 31：等一件可能永遠不會發生的事。期限是「哪一個 tick」，不是「再等多久」：呼叫者都寫成迴圈，
 *  用多久的話，每醒來一次就重新算起，一直被吵醒的人就永遠等不完。
 *  被叫醒與時間到可能在同一個 tick：先做的那一個把它從 queue 拿掉，後面那一個就看不到它了，所以不會兩個都算。 */
int sleep_on_until(struct wait_queue *q, uint32_t tick) {
    struct task *t = task_current();
    if (tick_due(tick)) {
        return -ETIMEDOUT;             /* 已經過了：不睡。pid 0 也靠這一行知道時間到（它不會真的睡）*/
    }
    t->wake_at = tick;
    t->timed_out = 0;
    t->has_deadline = 1;
    int e = sleep_on_intr(q);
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

void wake_one(struct wait_queue *q) {
    struct task *t = q->head;
    if (t) {
        wait_remove(t);
        task_ready(t);
    }
}

void wake_all(struct wait_queue *q) {
    while (q->head) {
        wake_one(q);
    }
}

/* 用錯了鎖：印出來再停。默默放過的話，要很久以後才在別的地方看到壞掉的資料或卡住的機器 */
static void mutex_panic(const char *why) {
    vga_write("mutex: PANIC: ");
    vga_write(why);
    for (;;) __asm__ volatile ("cli; hlt");
}

void mutex_lock(struct mutex *m) {
    uint32_t flags = irq_save();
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
