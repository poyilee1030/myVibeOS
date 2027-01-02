/* =============================================================================
 * lock.c — 給程式用的鎖：mutex、條件變數、semaphore（Step 51）
 * =============================================================================
 *  沒有人搶的時候，一條原子指令就結束，不進 kernel。搶不到才呼叫 futex_wait 去睡：「如果那一格還是這個值，就讓我睡」。
 *  這句「如果」由 kernel 在睡下去之前再看一次：看完到睡著之間，放鎖的人插不進來，不然他叫醒的時候我還沒睡，之後就沒有人叫我了。
 *
 *  kernel 不知道什麼是 mutex。它只看得到一個位址和一個數字，下面三種都是用它拼出來的。
 * ========================================================================== */
#include "ulib.h"

/* state：0 = 沒有人拿著；1 = 有人拿著；2 = 有人拿著，而且可能有人在睡。
 *  分出 2，放鎖的人才知道要不要進 kernel 叫人 */
void mutex_lock(struct mutex *m) {
    int was = __sync_val_compare_and_swap(&m->state, 0, 1);
    if (was == 0) {
        return;                                        /* 多半是這樣 */
    }
    do {                                               /* 換成 2：睡醒拿到的人不知道後面還有沒有別人，只好也寫 2 */
        if (was == 2 || __sync_val_compare_and_swap(&m->state, 1, 2) != 0) {
            futex_wait(&m->state, 2);                  /* 已經不是 2 的話馬上回來。收到 signal 也會醒：反正要再看一次 */
        }
        was = __sync_val_compare_and_swap(&m->state, 0, 2);
    } while (was != 0);
}

void mutex_unlock(struct mutex *m) {
    if (__sync_lock_test_and_set(&m->state, 0) == 2) { /* 先放掉再叫：醒來的人才拿得到 */
        futex_wake(&m->state, 1);
    }
}

/* 條件變數：拿著 m 進來，回來時也拿著。放掉 m 和睡著要像一次做完：先記下號碼再放，
 *  有人在這中間叫了，號碼就變了，futex_wait 會馬上回來 */
void cond_wait(struct cond *c, struct mutex *m) {
    int seen = c->turn;
    c->waiting++;                                      /* m 保護的 */
    mutex_unlock(m);
    futex_wait(&c->turn, seen);
    mutex_lock(m);
    c->waiting--;
}

static void wake(struct cond *c, int n) {
    if (c->waiting) {                                  /* 沒有人在等就不進 kernel。要拿著 m 呼叫，才不會看到舊的 */
        __sync_fetch_and_add(&c->turn, 1);
        futex_wake(&c->turn, n);
    }
}
void cond_signal(struct cond *c)    { wake(c, 1); }
void cond_broadcast(struct cond *c) { wake(c, 1 << 30); }

/* semaphore：還有幾份。拿一份，沒有就睡；還一份，有人在等才進 kernel。
 *  「幾份」與「幾個人在等」放在同一個數字裡，sem_up 加一的那一條指令就同時看到兩個。分成兩個的話，加完一還要再看另一個：
 *  這時候別條可能已經拿走、用完、把 semaphore 的記憶體還掉了。放掉之後就不能再看它一眼，只能拿位址去叫人 */
#define WAITER 0x10000u
#define COUNT  0x0FFFFu

static int take_one(struct sem *s, unsigned me) {      /* me：已經說過「我在等」的話是 WAITER，拿到的同時一起減掉 */
    unsigned v;
    while ((v = s->value) & COUNT) {
        if (__sync_bool_compare_and_swap(&s->value, v, v - 1 - me)) return 1;
    }
    return 0;
}

void sem_down(struct sem *s) {
    if (take_one(s, 0)) return;
    __sync_fetch_and_add(&s->value, WAITER);           /* 先說我在等，再睡 */
    while (!take_one(s, WAITER)) {
        unsigned v = s->value;
        if (!(v & COUNT)) futex_wait((volatile int *)&s->value, (int)v);   /* 中間有人還了一份，數字就變了，不會睡 */
    }
}

void sem_up(struct sem *s) {
    if (__sync_fetch_and_add(&s->value, 1) >= WAITER) futex_wake((volatile int *)&s->value, 1);
}
