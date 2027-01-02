/* =============================================================================
 * pty.c — pseudo-terminal（Step 56）
 * =============================================================================
 *
 * 【為什麼兩條 pipe 不夠】shell 用 pipe 也能讀寫。可是 Ctrl+C 不是一個字，是「請前景那一組停下來」：
 *  要有人記得前景是誰，而且每個終端機各有各的。所以 pty 是「兩條環，加上一個 tty」。
 *
 *      終端機程式（master）                         shell（slave，fd 0、1、2）
 *        write 打的字  ──── keys（256）  ────▶  read
 *        read  要印的字 ◀──── text（2048）────  write
 *
 * 【誰可以等】shell 印得比終端機畫得快，要等，所以 slave 的 write 會睡。反過來不行：終端機寫字的時候如果也睡，
 *  而 shell 正在等終端機把要印的字讀走，兩邊就互相等。所以 master 的 write 從來不睡，放不下就少收幾個，和真的鍵盤一樣。
 *
 * 【關掉】終端機那一頭沒有人了：睡在 read 的醒來、讀到檔尾；還在跑的收到 SIGHUP（「電話掛斷了」），不讀不寫的程式也會結束。
 *
 *  全部都在大鎖裡，中斷關著（system call 一路都是）。
 * ========================================================================== */

#include "pty.h"
#include "file.h"
#include "heap.h"
#include "paging.h"
#include "poll.h"
#include "process.h"
#include "signal.h"
#include "syscall_nr.h"
#include "task.h"
#include "uaccess.h"
#include "wait.h"

#define KEYS 256u                            /* 都是 2 的次方 */
#define TEXT 2048u
#define CTRL_C 3

struct ring {
    uint32_t head, tail;
    struct wait_queue readers, writers;
};

struct pty {
    struct tty tty;
    int open[2];                             /* [0] slave、[1] master：還有人拿著嗎 */
    struct ring in, out;
    uint8_t keys[KEYS], text[TEXT];
};

struct tty console_tty;

struct pty *pty_create(void) {
    struct pty *p = kmalloc(sizeof *p);
    if (p) {
        p->tty.foreground = 0;
        p->open[0] = p->open[1] = 1;
        p->in = p->out = (struct ring){ 0 };
    }
    return p;
}

struct tty *pty_tty(struct pty *p) { return &p->tty; }

static uint32_t used(const struct ring *r) { return r->head - r->tail; }

/* 先把使用者的頁準備好，再看環（和 pipe.c 同一個理由）。slave 一次最多到 Enter 為止：後面的字可能是下一個程式的（console_read）*/
int pty_read(struct pty *p, int master, uint32_t ubuf, uint32_t len) {
    struct ring *r = master ? &p->out : &p->in;
    const uint8_t *from = master ? p->text : p->keys;
    uint32_t size = master ? TEXT : KEYS, most = len < size ? len : size;
    if (len == 0) {
        return user_range_ok(ubuf, 0, 1) ? 0 : -EFAULT;
    }
    for (;;) {
        if (user_pages_in(ubuf, most, 1) != 0) {
            return -EFAULT;
        }
        if (used(r)) {
            break;
        }
        if (!p->open[!master]) {
            return 0;                        /* 另一頭沒有人了，也不會再有字 */
        }
        if (sleep_on_intr(&r->readers) != 0) {
            return -EINTR;
        }
    }
    uint32_t n = 0;
    while (n < most && used(r)) {
        uint8_t c = from[r->tail++ % size];
        copy_to_user(ubuf + n++, &c, 1);     /* 剛準備好：不會失敗、不會睡 */
        if (!master && c == '\n') break;
    }
    wake_all(&r->writers);
    poll_changed();
    return (int)n;
}

static int type(struct pty *p, uint32_t ubuf, uint32_t len) {
    uint32_t n = 0;
    for (uint8_t c; n < len; n++) {
        if (copy_from_user(&c, ubuf + n, 1) != 0) {
            return n ? (int)n : -EFAULT;
        }
        if (c == CTRL_C) {
            p->in.tail = p->in.head;         /* 之前打的都不要了（keyboard_byte 也這樣）*/
            signal_group(p->tty.foreground, SIGINT);
        } else if (used(&p->in) < KEYS) {
            p->keys[p->in.head++ % KEYS] = c;
        } else {
            break;                           /* 程式很久沒有讀了：剩下的不收。Ctrl+C 一定要收，卡住的程式正好就是不讀的那一種 */
        }
    }
    wake_all(&p->in.readers);
    poll_changed();
    return (int)n;
}

int pty_write(struct pty *p, int master, uint32_t ubuf, uint32_t len) {
    if (master) {
        return p->open[0] ? type(p, ubuf, len) : -EPIPE;
    }
    uint32_t done = 0;
    while (done < len) {
        uint32_t want = len - done < 256 ? len - done : 256;
        if (user_pages_in(ubuf + done, want, 0) != 0) {
            return done ? (int)done : -EFAULT;
        }
        if (!p->open[1]) {
            signal_send(task_current()->proc, SIGPIPE);
            return done ? (int)done : -EPIPE;
        }
        if (used(&p->out) == TEXT) {
            if (sleep_on_intr(&p->out.writers) != 0) return done ? (int)done : -EINTR;
            continue;
        }
        for (; want && used(&p->out) < TEXT; want--) {
            copy_from_user(&p->text[p->out.head++ % TEXT], ubuf + done++, 1);
        }
        wake_all(&p->out.readers);
        poll_changed();
    }
    return (int)done;
}

void pty_print(struct pty *p, const char *s) {
    while (*s && used(&p->out) < TEXT) p->text[p->out.head++ % TEXT] = (uint8_t)*s++;
    wake_all(&p->out.readers);
    poll_changed();
}

int pty_ready(struct pty *p, int master, int out) {
    const struct ring *r = master == out ? &p->in : &p->out;      /* master 寫、slave 讀的是 in */
    if (!p->open[!master]) return 1;
    return out ? master || TEXT - used(r) >= POLL_ROOM : used(r) != 0;
}

void pty_close(struct pty *p, int master) {
    p->open[master] = 0;
    wake_all(&p->in.readers);
    wake_all(&p->out.readers);
    wake_all(&p->out.writers);
    poll_changed();
    if (!p->open[!master]) {
        kfree(p);
        return;
    }
    for (uint32_t i = 0; master && i < MAX_PROCS; i++) {          /* 不只前景那一組：背景的、shell 自己，都是在這個終端機裡開的 */
        struct process *q = process_at(i);
        if (q && q->threads && file_has_pty(q, p)) signal_send(q, SIGHUP);
    }
}
