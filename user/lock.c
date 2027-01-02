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

/* semaphore：還有幾份。拿一份，沒有就睡；還一份，有人在睡才進 kernel */
void sem_down(struct sem *s) {
    for (;;) {
        int n = s->count;
        while (n > 0) {
            int was = __sync_val_compare_and_swap(&s->count, n, n - 1);
            if (was == n) return;
            n = was;
        }
        __sync_fetch_and_add(&s->waiting, 1);          /* 先說我要睡了，再請 kernel 看一次是不是還是 0 */
        futex_wait(&s->count, 0);
        __sync_fetch_and_sub(&s->waiting, 1);
    }
}

void sem_up(struct sem *s) {
    __sync_fetch_and_add(&s->count, 1);                /* 先放上去，再看有沒有人在睡：和上面的順序相反，兩邊至少有一邊看得到對方 */
    if (s->waiting) futex_wake(&s->count, 1);
}
