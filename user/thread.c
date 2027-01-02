/* =============================================================================
 * thread.c — 執行緒的使用者那一半（Step 49）
 * =============================================================================
 *  kernel 只管「誰在跑」：它自己的 4 KB kernel 堆疊與 PCB。使用者的堆疊是程式自己的記憶體，由這裡用 mmap 要、join 之後還。
 *  kernel 在每一段 mmap 之間都空一頁，所以堆疊用超過會 #PF，不會寫進隔壁的堆疊。
 *
 *  一段 16 KB，由高往低：
 *      struct thread            這一條的資料（執行緒自己不會碰到它：堆疊從它下面開始）
 *      fn 的參數、返回位址      kernel 放的
 *      堆疊往下長
 *  這樣就不用另外一張表：兩條執行緒同時開新的，也沒有共用的東西要搶。
 * ========================================================================== */
#include "ulib.h"

#define STACK 16384

/* 每一條都從這裡開始。fn 直接當起點的話，它 return 的時候堆疊上沒有返回位址 */
static void first(void *arg) {
    struct thread *t = arg;
    thread_exit(t->fn(t->arg));
}

/* 開一條新的，跑 fn(arg)；開不起來回 0。arg 指到的東西要活到 fn 用完為止：給自己區域變數的位址、然後就返回，是最常見的錯 */
struct thread *thread_start(int (*fn)(void *), void *arg) {
    int base = mmap(-1, STACK, 0);
    if (base < 0) {
        return 0;
    }
    struct thread *t = (struct thread *)(long)(base + STACK) - 1;
    t->fn = fn;
    t->arg = arg;
    t->base = base;
    t->tid = thread_create(first, t, t);
    if (t->tid < 0) {
        munmap(base);
        return 0;
    }
    return t;
}

/* 等它結束、拿它 return 的值，再還它的堆疊。堆疊不能由它自己還：它還站在上面 */
int thread_end(struct thread *t, int *value) {
    int e = thread_join(t->tid, value);
    if (e == 0) {
        munmap(t->base);
    }
    return e;
}
