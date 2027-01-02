/* =============================================================================
 * poll.c — 同時等好幾個 fd：哪一個先好就先處理哪一個（Step 55）
 * =============================================================================
 *
 * 【一條 queue】一個 task 一次只能睡在一條 wait queue 上，可是要等的 fd 有好幾個，各有各的 queue。
 *  所以另外放一條，全部在 poll 的人都睡這裡：任何一個 fd 有變化就全部叫醒，各自把自己的清單重看一遍。
 *  大部分的人會白醒一次，再睡回去。等的人不多，夠用了（Linux 是一個人同時掛在很多條上）。
 *
 * 【看完清單到睡著之間】別顆 CPU 上的人可能剛好在這時候把東西放進 pipe：清單看過了，他還沒睡，叫醒就落空了。
 *  所以記一個號碼，每次有變化就加一。看清單之前先抄下號碼，要睡的時候拿著鎖再看一次：不一樣就不睡，回去重看。
 *
 * 【沒有人在等的時候】pipe 每讀寫一次都會呼叫 poll_changed，平常只看 pollers 是 0 就返回。會不會剛好漏掉？
 *  等的人先把 pollers 加一，才去看 pipe；看 pipe 要拿它的鎖。他看到「空的」，表示寫的人還沒拿到那把鎖，
 *  等寫的人拿到、放掉，再來看 pollers，一定看得到那個一。
 * ========================================================================== */

#include "poll.h"
#include "file.h"
#include "io.h"
#include "lock.h"
#include "pit.h"
#include "signal.h"
#include "syscall_nr.h"
#include "wait.h"

static struct spinlock lock = { .rank = RANK_PIPE };
static volatile uint32_t pollers, changes;
static struct wait_queue sleepers;

void poll_changed(void) {
    if (!pollers) {
        return;
    }
    uint32_t irq = irq_save();
    spin_lock(&lock);
    changes++;
    spin_unlock(&lock);
    irq_restore(irq);
    wake_all(&sleepers);
}

static int look(struct task *t, struct pollent *list, uint32_t n) {
    int ready = 0;
    for (uint32_t i = 0; i < n; i++) {
        list[i].ready = (short)file_ready(t, list[i].fd, list[i].want);
        ready += list[i].ready != 0;
    }
    return ready;
}

int poll_wait(struct task *t, struct pollent *list, uint32_t n, int32_t ms) {
    uint32_t give_up = pit_ticks() + pit_ms_to_ticks(ms < 0 ? 0 : (uint32_t)ms);
    int ready, e = 0;
    __asm__ volatile ("lock incl %0" : "+m"(pollers));
    for (;;) {
        uint32_t seen = changes;
        ready = look(t, list, n);
        if (ready || e || ms == 0) {           /* 時間到或有 signal 的同一刻，也可能剛好有一個好了：所以醒來先看再說 */
            break;
        }
        uint32_t irq = irq_save();
        spin_lock(&lock);
        if (changes == seen) {
            e = ms < 0 ? sleep_on_lock(&sleepers, &lock) : sleep_on_lock_until(&sleepers, &lock, give_up);
        } else {                               /* 別的 pipe 一直有人用的話，每次都不一樣：時間到了、有 signal，也要停 */
            spin_unlock(&lock);
            e = signal_pending(t) ? -EINTR : ms >= 0 && tick_due(give_up) ? -ETIMEDOUT : 0;
        }
        irq_restore(irq);
    }
    __asm__ volatile ("lock decl %0" : "+m"(pollers));
    return ready ? ready : e == -EINTR ? e : 0;
}
