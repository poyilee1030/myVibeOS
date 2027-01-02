/* =============================================================================
 * futex.c — 給 ring 3 的鎖用的「睡」與「叫醒」（Step 51）
 * =============================================================================
 *  鎖本身是使用者記憶體裡的一個 int，拿與放都在 ring 3 用原子指令做（user/lock.c）。kernel 只幫兩件事：
 *      futex_wait(addr, val)   *addr 還是 val 的話，睡到有人叫
 *      futex_wake(addr, n)     叫醒睡在 addr 上的 n 個
 *
 *  【睡之前再看一次】看值與排進 queue 都拿著這一格的鎖，叫醒的人也要先拿到它。他是先改了值才來叫的，所以：
 *   他先拿到鎖，我們看到的就是新的值，不睡；我們先拿到，他來的時候我們已經在 queue 上了。和 pipe 的做法一樣（Step 43）。
 *
 *  【怎麼認人】用「哪個位址空間 + 哪個位址」。queue 只有 BUCKETS 條，照位址分；不同的位址可能排在同一條上，
 *   所以每個人在 PCB 記下自己等的是哪一個，叫的時候一個一個對。fork 之後共用的頁（MAP_SHARED）不算同一個：只給同一個行程的執行緒用。
 *
 *  不拿大鎖：碰的是自己的頁與自己的小鎖。
 * ========================================================================== */

#include "futex.h"
#include "io.h"
#include "lock.h"
#include "paging.h"
#include "syscall_nr.h"
#include "task.h"
#include "wait.h"

#define BUCKETS 16u                          /* user/locks.c 的測試也知道這個數字 */

static struct bucket {
    struct spinlock lock;
    struct wait_queue q;
} buckets[BUCKETS] = { [0 ... BUCKETS - 1] = { .lock = { .rank = RANK_PIPE } } };

static struct bucket *bucket_of(uint32_t addr) {
    return &buckets[addr / 4 % BUCKETS];
}

int32_t futex_wait(uint32_t addr, uint32_t val) {
    struct bucket *b = bucket_of(addr);
    if (addr % 4) {
        return -EINVAL;
    }
    if (user_pages_in(addr, 4, 0) != 0) {    /* 在拿鎖之前：可能要等大鎖、讀硬碟。弄好之後到看完為止不會走到門口，所以不會又不見 */
        return -EFAULT;
    }
    spin_lock(&b->lock);
    if (*(volatile uint32_t *)addr != val) {
        spin_unlock(&b->lock);
        return -EAGAIN;
    }
    race_window();
    task_current()->futex = addr;
    sleep_on_lock(&b->q, &b->lock);          /* 不用它的結果：被叫醒之後、還沒跑之前可能又來一個 signal。叫的人已經算了這一個，說成 signal 的話就少醒一個 */
    return task_current()->futex ? -EINTR : 0;
}

int32_t futex_wake(uint32_t addr, uint32_t n) {
    struct bucket *b = bucket_of(addr);
    spin_lock(&b->lock);
    int32_t woken = wake_some(&b->q, addr, n);
    spin_unlock(&b->lock);
    return woken;
}
