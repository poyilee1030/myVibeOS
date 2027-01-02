/* =============================================================================
 * wait.h — 睡著與叫醒：wait queue、mutex、semaphore（Step 25）
 * =============================================================================
 *  「等一件事發生」的 task 不再一直讓出、一直回來看：它離開排程的行列（TASK_BLOCKED），掛在一條
 *  wait queue 上；讓那件事發生的人（中斷 handler 或另一個 task）負責叫醒它。
 *
 *  固定的寫法——檢查與睡著都在關中斷的同一段裡，而且是 while、不是 if：
 *      uint32_t flags = irq_save();
 *      while (!條件) sleep_on(&q);
 *      …用掉那個條件…
 *      irq_restore(flags);
 * ========================================================================== */
#ifndef WAIT_H
#define WAIT_H

struct task;

struct wait_queue {                    /* 先睡的先醒；串在 PCB 的 wait_next 上。全部是 0 = 空的 */
    struct task *head, *tail;
};

/* 下面幾個都要在關中斷的時候呼叫 */
void sleep_on(struct wait_queue *q);   /* 睡在 q 上、換別人跑；被叫醒才返回。條件要自己再檢查一次 */
int  sleep_on_intr(struct wait_queue *q);   /* 同上，但收到 signal 也會醒：回 -EINTR，呼叫者要放棄、一路返回（Step 28）*/
/* 同 sleep_on_intr，但「條件」是 l 保護的，不是大鎖（Step 43）：拿著 l 進來，排好隊才放掉；返回時沒有拿著 */
struct spinlock;
int  sleep_on_lock(struct wait_queue *q, struct spinlock *l);
/* 同上，最多睡到 tick 這個時刻：時間到回 -ETIMEDOUT（Step 31）。一個 task 一次只能睡在一條 queue 上，所以「等人叫」和「等時間」要合在一起 */
int  sleep_on_lock_until(struct wait_queue *q, struct spinlock *l, unsigned tick);   /* 兩個都要（Step 55）*/
int  sleep_on_until(struct wait_queue *q, unsigned tick);
void wake_one(struct wait_queue *q);   /* 叫醒最早睡的那一個；沒有人在睡就什麼都不做 */
void wake_all(struct wait_queue *q);
int  wake_some(struct wait_queue *q, unsigned futex, unsigned n);   /* 只叫同一個行程、等同一個位址的（futex.c；Step 51）；回傳叫醒幾個 */
void wait_remove(struct task *t);      /* 把 t 從它睡的那一條拿掉（task_kill、時間到）；沒在睡就不做事。要拿著 sched_lock */

/* mutex：一次只有一個 task 能拿著。拿不到就睡；只有拿著的人能放。中斷 handler 裡不能用（handler 不能睡）*/
struct mutex {
    struct task *owner;                /* 0 = 沒有人拿著 */
    struct wait_queue q;
    unsigned waits;                    /* 拿不到、只好等的次數（觀察用）*/
};
void mutex_lock(struct mutex *m);
void mutex_unlock(struct mutex *m);

/* semaphore：還有幾份可以拿。down 拿一份、沒有就睡；up 還一份、叫醒一個——誰都可以 up，中斷 handler 也行 */
struct semaphore {
    unsigned count;
    struct wait_queue q;
};
void sem_down(struct semaphore *s);
void sem_up(struct semaphore *s);

#endif /* WAIT_H */
