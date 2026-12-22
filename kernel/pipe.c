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
 *  三個函式都在 system call 裡（或 reap 裡），中斷是關著的：檢查與睡著之間沒有空隙。
 * ========================================================================== */

#include "pipe.h"
#include "heap.h"
#include "signal.h"
#include "syscall_nr.h"
#include "task.h"
#include "uaccess.h"
#include "wait.h"

struct pipe {
    uint8_t  buf[PIPE_SIZE];
    uint32_t head, tail;
    int      open[2];                  /* [0] 讀端、[1] 寫端：還開著嗎 */
    struct wait_queue readers, writers;
};

struct pipe *pipe_create(void) {
    struct pipe *p = kmalloc(sizeof *p);
    if (p) {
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

int pipe_read(struct pipe *p, uint32_t ubuf, uint32_t len) {
    if (copy_to_user(ubuf, "", 0) != 0) {
        return -EFAULT;                /* 指標先看過：不要睡了很久才發現它是壞的 */
    }
    while (len && p->head == p->tail) {
        if (!p->open[1]) {
            return 0;                  /* 空的，而且不會再有了：檔尾 */
        }
        if (sleep_on_intr(&p->readers) != 0) {
            return -EINTR;             /* Step 28 */
        }
    }
    uint32_t done = 0;                 /* 有多少拿多少，不等湊滿 */
    while (done < len && p->head != p->tail) {
        uint32_t left = p->head - p->tail;
        uint32_t n = run_of(p->tail, left < len - done ? left : len - done);
        if (copy_to_user(ubuf + done, p->buf + (p->tail & (PIPE_SIZE - 1)), n) != 0) {
            break;                     /* 沒交出去的還留在環裡 */
        }
        p->tail += n;
        done += n;
    }
    if (done) {
        wake_all(&p->writers);         /* 有空位了 */
    }
    return done || !len ? (int)done : -EFAULT;
}

int pipe_write(struct pipe *p, uint32_t ubuf, uint32_t len) {
    uint8_t chunk;
    if (copy_from_user(&chunk, ubuf, 0) != 0) {
        return -EFAULT;
    }
    uint32_t done = 0;
    while (done < len) {
        if (!p->open[0]) {
            signal_send(task_current(), SIGPIPE);   /* Step 28：預設就結束了；忽略它的才看得到 -EPIPE */
            return done ? (int)done : -EPIPE;   /* 沒有人會讀了 */
        }
        uint32_t room = PIPE_SIZE - (p->head - p->tail);
        if (room == 0) {
            if (sleep_on_intr(&p->writers) != 0) {
                return done ? (int)done : -EINTR;   /* 已經放進去的算數 */
            }
            continue;                  /* 醒來從頭看：可能是有空位，也可能是讀端關了 */
        }
        uint32_t n = run_of(p->head, room < len - done ? room : len - done);
        if (copy_from_user(p->buf + (p->head & (PIPE_SIZE - 1)), ubuf + done, n) != 0) {
            return done ? (int)done : -EFAULT;
        }
        p->head += n;
        done += n;
        wake_all(&p->readers);         /* 有東西了 */
    }
    return (int)done;
}

void pipe_close(struct pipe *p, int write_end) {
    p->open[write_end] = 0;
    wake_all(&p->readers);
    wake_all(&p->writers);
    if (!p->open[0] && !p->open[1]) {
        kfree(p);                      /* 兩端都沒有人了，也就不可能有人睡在上面 */
    }
}
