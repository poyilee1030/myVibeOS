/* =============================================================================
 * pipe.c — 管線：Step 25 的生產者與消費者，換成兩個行程（Step 27）
 * =============================================================================
 *
 * 【環】head 是總共寫進來幾個 byte、tail 是總共讀走幾個，都一直往上加；差就是現在裝著幾個（和鍵盤的一樣）。
 *
 * 【檔尾】讀的人分不出「現在剛好沒有」和「再也不會有」，除非看寫端：寫端全部關掉，才是檔尾。
 *  所以忘了關一個寫端，讀的人就永遠等下去——連讀的人自己手上那一份寫端也算。
 *
 * 【誰叫醒誰】寫進東西叫醒讀的人，讀走東西叫醒寫的人；關掉一端，叫醒另一端的人，讓他們發現不用等了。
 *  Step 43 起每條 pipe 有自己的一把鎖，保護環與兩端開著沒有；讀寫不用拿大鎖，兩條 pipe 可以同時搬資料。
 *  檢查與睡著之間沒有空隙，靠的是 sleep_on_lock：排好隊才放掉這把鎖。
 * ========================================================================== */

#include "pipe.h"
#include "heap.h"
#include "io.h"
#include "lock.h"
#include "paging.h"
#include "signal.h"
#include "syscall_nr.h"
#include "poll.h"
#include "process.h"
#include "task.h"
#include "uaccess.h"
#include "wait.h"

struct pipe {
    struct spinlock lock;
    uint8_t  buf[PIPE_SIZE];
    uint32_t head, tail;
    int      open[2];                  /* [0] 讀端、[1] 寫端：還開著嗎 */
    struct wait_queue readers, writers;
};

struct pipe *pipe_create(void) {
    struct pipe *p = kmalloc(sizeof *p);
    if (p) {
        p->lock = (struct spinlock){ .rank = RANK_PIPE };
        p->head = p->tail = 0;
        p->open[0] = p->open[1] = 1;
        p->readers.head = p->readers.tail = 0;
        p->writers.head = p->writers.tail = 0;
    }
    return p;
}

/* 從位置 pos 起連續的一段最多幾個：不超過 n，也不超過緩衝區的結尾 */
static uint32_t run_of(uint32_t pos, uint32_t n) {
    uint32_t room = PIPE_SIZE - (pos & (PIPE_SIZE - 1));
    return n < room ? n : room;
}

/* 【先把使用者的頁準備好，再看環】（Step 35）那些頁可能還在硬碟上，把它們弄進來要睡，睡的時候別人可以讀走環裡的東西。
 *  順序反過來（先算好有幾個、再抄）的話，醒來時算好的已經不對了：同一段資料交給兩個人。
 *  user_pages_in 之後到 tail 往前推為止，中間沒有會睡的事。一次最多準備 PIPE_SIZE：環裡也不會有更多。
 *  Step 43：準備頁可能要等大鎖，所以也一定要在拿 p->lock 之前（順序是大鎖在前）。拿到之後到抄完，中斷關著，
 *  別顆要搬我們的頁得先等我們停在大鎖外面（klock_stop），所以準備好的不會不見。 */
int pipe_read(struct pipe *p, uint32_t ubuf, uint32_t len) {
    if (len == 0) {
        return user_range_ok(ubuf, 0, 1) ? 0 : -EFAULT;
    }
    uint32_t done = 0;                 /* 有多少拿多少，不等湊滿 */
    while (done < len) {
        uint32_t want = len - done < PIPE_SIZE ? len - done : PIPE_SIZE;
        if (user_pages_in(ubuf + done, want, 1) != 0) {   /* 指標是壞的也在這裡發現，不會睡了很久才知道 */
            if (done) break;           /* 沒交出去的還留在環裡 */
            return -EFAULT;
        }
        spin_lock(&p->lock);
        if (p->head == p->tail) {
            int end = done || !p->open[1];     /* 拿到了一些；或是空的，而且不會再有了：檔尾 */
            if (end) {
                spin_unlock(&p->lock);
                break;
            }
            if (sleep_on_lock(&p->readers, &p->lock) != 0) return -EINTR;   /* Step 28 */
            continue;                  /* 醒來從頭看：環可能又空了 */
        }
        while (want && p->head != p->tail) {   /* 繞過緩衝區的結尾時要分兩段 */
            uint32_t left = p->head - p->tail;
            uint32_t n = run_of(p->tail, left < want ? left : want);
            copy_to_user(ubuf + done, p->buf + (p->tail & (PIPE_SIZE - 1)), n);   /* 剛準備好：不會失敗、不會睡 */
            p->tail += n;
            done += n;
            want -= n;
        }
        spin_unlock(&p->lock);
        wake_all(&p->writers);         /* 有空位了 */
        poll_changed();
    }
    return (int)done;
}

int pipe_write(struct pipe *p, uint32_t ubuf, uint32_t len) {
    if (len == 0) {
        return user_range_ok(ubuf, 0, 0) ? 0 : -EFAULT;
    }
    uint32_t done = 0;
    while (done < len) {
        uint32_t want = len - done < PIPE_SIZE ? len - done : PIPE_SIZE;
        if (user_pages_in(ubuf + done, want, 0) != 0) {   /* 也是先準備好，再看環 */
            return done ? (int)done : -EFAULT;
        }
        spin_lock(&p->lock);
        if (!p->open[0]) {
            spin_unlock(&p->lock);
            signal_send(task_current()->proc, SIGPIPE);   /* Step 28：預設就結束了；忽略它的才看得到 -EPIPE */
            return done ? (int)done : -EPIPE;   /* 沒有人會讀了 */
        }
        if (p->head - p->tail == PIPE_SIZE) {
            if (sleep_on_lock(&p->writers, &p->lock) != 0) return done ? (int)done : -EINTR;   /* 已經放進去的算數 */
            continue;                  /* 醒來從頭看：可能是有空位，也可能是讀端關了 */
        }
        while (want && p->head - p->tail < PIPE_SIZE) {
            uint32_t room = PIPE_SIZE - (p->head - p->tail);
            uint32_t n = run_of(p->head, room < want ? room : want);
            copy_from_user(p->buf + (p->head & (PIPE_SIZE - 1)), ubuf + done, n);
            p->head += n;
            done += n;
            want -= n;
        }
        spin_unlock(&p->lock);
        wake_all(&p->readers);         /* 有東西了 */
        poll_changed();
    }
    return (int)done;
}

int pipe_ready(struct pipe *p, int write_end) {
    uint32_t irq = irq_save();
    spin_lock(&p->lock);
    uint32_t used = p->head - p->tail;
    int yes = write_end ? PIPE_SIZE - used >= POLL_ROOM || !p->open[0] : used || !p->open[1];
    spin_unlock(&p->lock);
    irq_restore(irq);
    return yes;
}

void pipe_close(struct pipe *p, int write_end) {
    uint32_t irq = irq_save();
    spin_lock(&p->lock);
    p->open[write_end] = 0;
    int last = !p->open[0] && !p->open[1];
    spin_unlock(&p->lock);
    irq_restore(irq);
    wake_all(&p->readers);
    wake_all(&p->writers);
    poll_changed();
    if (last) {
        kfree(p);                      /* 兩端都沒有人了，也就不可能有人睡在上面 */
    }
}
