/* =============================================================================
 * tcp.c — TCP：連線的狀態（Step 44）
 * =============================================================================
 *
 * 【連線在哪裡】線上什麼都沒有，只有兩邊各記的一份：對方是誰、我送到第幾號、對方送到第幾號、現在是什麼狀態。
 *  SYN、SYN＋ACK、ACK 三個封包之後，兩邊都知道對方從幾號開始，也知道對方知道。SYN 與 FIN 各佔一個序號，
 *  所以它們也能被確認、也排得出先後。
 *
 * 【狀態】我先關走左邊，對方先關走右邊；名字照 RFC 9293。
 *      SYN_SENT ──SYN＋ACK──▶ ESTABLISHED
 *        我關：FIN_WAIT_1 ─▶ FIN_WAIT_2 ─▶ TIME_WAIT        對方關：CLOSE_WAIT ─▶ 我關：LAST_ACK ─▶ 沒了
 *
 * 【TIME_WAIT】先關的那一邊還要等 60 秒。最後一個 ACK 掉了的話，對方會再送一次 FIN，要有人回答；
 *  這條連線遲到的封包，也不能被下一條用同樣四個號碼的連線收下。
 *
 * 【誰和誰同時動】表由大鎖保護。system call 關著中斷跑；netd 開著中斷跑，所以它進來的每一條路自己關。
 *  會睡的只有 tcp_connect（問 MAC、等回答）與 tcp_read_end；睡著的時候程式還拿著 fd，那一格不會被別人拿走。
 *
 * 【時間】每一條連線最多在等一個期限。到期的事由 netd 做；期限是 system call 設的時候，netd 可能已經睡了，
 *  而且睡得比新的期限久，所以要叫醒它（arm）。
 *
 * 【這一步還沒有】收送資料（Step 45）：沒有地方放，所以告訴對方的視窗是 0。也不重送（Step 46）：
 *  SYN 或 FIN 掉了，就等到放棄為止。
 * ========================================================================== */

#include "tcp.h"
#include "io.h"
#include "ip.h"
#include "net.h"
#include "pit.h"
#include "syscall_nr.h"
#include "wait.h"

#define GIVE_UP   (10 * PIT_HZ)        /* 送了 SYN 或 FIN，等這麼久沒有回音就算了 */
#define TIME_WAIT_TICKS (60 * PIT_HZ)  /* 兩倍的封包最長壽命。規格取 2 分鐘，我們取 30 秒 */
#define FIN_WAIT_2_TICKS (60 * PIT_HZ) /* 我們關了、對方一直不關：不能永遠佔著一格 */

enum state { CLOSED, SYN_SENT, SYN_RCVD, ESTABLISHED, FIN_WAIT_1, FIN_WAIT_2, CLOSING, TIME_WAIT, CLOSE_WAIT, LAST_ACK };

static const char *const state_name[] = { "CLOSED", "SYN_SENT", "SYN_RCVD", "ESTABLISHED", "FIN_WAIT_1", "FIN_WAIT_2",
                                          "CLOSING", "TIME_WAIT", "CLOSE_WAIT", "LAST_ACK" };

struct tcp {                           /* CLOSED 而且沒有 fd 指著它 = 空的格子 */
    enum state state;
    int      held;                     /* 1 = 還有 fd 指著它 */
    int      opened;                   /* 1 = 連上過 */
    int      error;                    /* 為什麼變成 CLOSED：-errno */
    uint32_t peer;
    uint16_t peer_port, local;
    uint32_t snd_una, snd_nxt;         /* 對方確認到哪裡；下一個要送的序號 */
    uint32_t rcv_nxt;                  /* 下一個要收的序號 */
    int      timed;                    /* 1 = 在等 deadline 這個 tick */
    uint32_t deadline;
    struct wait_queue changed;         /* 狀態變了就叫醒睡在這裡的人 */
};

static struct tcp table[TCP_MAX];

struct seg {                           /* 收到的一段，已經換成自己的 byte 順序 */
    uint32_t src, seq, ack, len;       /* len：佔幾個序號（SYN 與 FIN 也算）*/
    uint16_t src_port, dst_port;
    uint8_t  flags;
};

/* ------------------------------------------------------------------ 送 */

/* f 的前 IP_SPACE bytes 之後填一個 TCP 標頭。沒有內容的封包都是這樣 */
static void fill(uint8_t *f, uint32_t dst, uint16_t local, uint16_t port, uint8_t flags, uint32_t seq, uint32_t ack) {
    struct tcp_hdr *h = (struct tcp_hdr *)(f + IP_SPACE);
    *h = (struct tcp_hdr){ .src_port = htons(local), .dst_port = htons(port), .seq = htonl(seq), .ack = htonl(ack),
                           .off = TCP_HLEN / 4 << 4, .flags = flags };   /* window 0：還沒有地方放資料 */
    h->sum = sum_end(sum_add(sum_pseudo(NET_IP, dst, IP_TCP, TCP_HLEN), h, TCP_HLEN));
}

static void send(const struct tcp *c, uint8_t flags, uint32_t seq) {
    uint8_t f[IP_SPACE + TCP_HLEN];
    fill(f, c->peer, c->local, c->peer_port, flags, seq, c->rcv_nxt);
    ip_reply(c->peer, IP_TCP, f, TCP_HLEN);   /* 不會睡。送不出去就當成掉在路上 */
}

static void send_ack(const struct tcp *c) {
    send(c, TCP_ACK, c->snd_nxt);
}

/* 「沒有這條連線」。序號要用對方認得的，不然他不會理：他確認過第幾號，就用那一號；
 *  他什麼都沒確認（第一個 SYN），就用 0，改成確認他送的 */
static void refuse(const struct seg *s) {
    uint8_t f[IP_SPACE + TCP_HLEN];
    if (s->flags & TCP_RST) {
        return;                        /* 兩邊互相說「沒有」就停不下來了 */
    }
    if (s->flags & TCP_ACK) {
        fill(f, s->src, s->dst_port, s->src_port, TCP_RST, s->ack, 0);
    } else {
        fill(f, s->src, s->dst_port, s->src_port, TCP_RST | TCP_ACK, 0, s->seq + s->len);
    }
    ip_reply(s->src, IP_TCP, f, TCP_HLEN);
}

/* ------------------------------------------------------------------ 表與時間 */

static struct tcp *find(uint32_t peer, uint16_t peer_port, uint16_t local) {
    for (int i = 0; i < TCP_MAX; i++) {    /* 四個號碼都要對；自己的位址只有一個，IP 那一層看過了 */
        struct tcp *c = &table[i];
        if (c->state != CLOSED && c->local == local && c->peer_port == peer_port && c->peer == peer) return c;
    }
    return 0;
}

int tcp_port_used(uint16_t local) {
    for (int i = 0; i < TCP_MAX; i++) {
        if (table[i].state != CLOSED && table[i].local == local) return 1;
    }
    return 0;
}

int tcp_deadline(uint32_t *tick) {
    int any = 0;
    for (int i = 0; i < TCP_MAX; i++) {
        if (table[i].timed && (!any || (int32_t)(table[i].deadline - *tick) < 0)) {
            *tick = table[i].deadline;
            any = 1;
        }
    }
    return any;
}

static void arm(struct tcp *c, uint32_t ticks) {
    uint32_t first, when = pit_ticks() + ticks;
    c->timed = 0;
    int sooner = !tcp_deadline(&first) || (int32_t)(when - first) < 0;
    c->timed = 1;
    c->deadline = when;
    if (sooner) {
        net_wake();                    /* netd 睡的時候看到的期限比這個晚（或沒有期限）*/
    }
}

/* 找一格：空的，不然趕走最早到期的 TIME_WAIT（它等最久了）。都沒有回 0 */
static struct tcp *claim(void) {
    struct tcp *best = 0;
    for (int i = 0; i < TCP_MAX; i++) {
        struct tcp *c = &table[i];
        if (c->state == CLOSED && !c->held) return c;
        if (c->state == TIME_WAIT && !c->held && (!best || (int32_t)(c->deadline - best->deadline) < 0)) best = c;
    }
    return best;
}

static void enter(struct tcp *c, enum state s) {
    c->state = s;
    c->opened |= s == ESTABLISHED;
    c->timed = 0;
    if (s == TIME_WAIT) arm(c, TIME_WAIT_TICKS);
    if (s == FIN_WAIT_2) arm(c, FIN_WAIT_2_TICKS);
    if (s == FIN_WAIT_1 || s == CLOSING || s == LAST_ACK || s == SYN_RCVD) arm(c, GIVE_UP);
    wake_all(&c->changed);
}

static void die(struct tcp *c, int error) {
    c->error = error;
    enter(c, CLOSED);
}

void tcp_expire(void) {
    uint32_t flags = irq_save();
    for (int i = 0; i < TCP_MAX; i++) {
        if (table[i].timed && tick_due(table[i].deadline)) {
            die(&table[i], -ETIMEDOUT);
        }
    }
    irq_restore(flags);
}

/* ------------------------------------------------------------------ 收 */

/* 照 RFC 9293 3.10.7 的順序：序號 → RST → SYN → ACK → FIN */
static void process(struct tcp *c, const struct seg *s) {
    if (c->state == SYN_SENT) {
        int answers = (s->flags & TCP_ACK) && s->ack == c->snd_nxt;
        if ((s->flags & TCP_ACK) && !answers) {
            refuse(s);                 /* 回答的不是我們的 SYN：上一條連線遲到的 */
        } else if (s->flags & TCP_RST) {
            if (answers) die(c, -ECONNREFUSED);   /* 沒有確認我們的 SYN 就不算：誰都能寄一個來 */
        } else if (s->flags & TCP_SYN) {
            c->rcv_nxt = s->seq + 1;   /* SYN 佔一個序號 */
            if (answers) {
                c->snd_una = s->ack;
                enter(c, ESTABLISHED);
                send_ack(c);
            } else {                   /* 兩邊同時打招呼，在路上交錯（自己連自己就是這樣）*/
                enter(c, SYN_RCVD);
                send(c, TCP_SYN | TCP_ACK, c->snd_una);
            }
        }
        return;
    }
    if (s->seq != c->rcv_nxt) {        /* 重複的、或跳號的：告訴他我們等的是第幾號 */
        if (s->flags & TCP_RST) {
            return;
        }
        if (c->state == TIME_WAIT && (s->flags & TCP_FIN)) {
            enter(c, TIME_WAIT);       /* 我們最後那個 ACK 掉了：再回一次，60 秒從頭算 */
        }
        send_ack(c);
        return;
    }
    if (s->flags & TCP_RST) {
        if (c->state != TIME_WAIT) {   /* 已經好好結束的，不用再被打斷 */
            die(c, c->state == SYN_RCVD ? -ECONNREFUSED : -ECONNRESET);
        }
        return;
    }
    if ((s->flags & TCP_SYN) || !(s->flags & TCP_ACK)) {
        if (s->flags & TCP_SYN) send_ack(c);
        return;
    }
    if ((int32_t)(s->ack - c->snd_nxt) > 0) {   /* 確認了還沒送的 */
        if (c->state == SYN_RCVD) refuse(s); else send_ack(c);
        return;
    }
    if ((int32_t)(s->ack - c->snd_una) > 0) {
        c->snd_una = s->ack;
        if (c->snd_una == c->snd_nxt) {          /* 送出去的都到了，最後一個是 SYN 或 FIN */
            switch (c->state) {
            case SYN_RCVD:   enter(c, ESTABLISHED); break;
            case FIN_WAIT_1: enter(c, FIN_WAIT_2); break;
            case CLOSING:    enter(c, TIME_WAIT); break;
            case LAST_ACK:   die(c, 0); return;
            default:         break;
            }
        }
    }
    if (c->state == SYN_RCVD) {
        return;                        /* 還沒有人確認我們的 SYN */
    }
    if (s->len > ((s->flags & TCP_FIN) != 0)) {
        send_ack(c);                   /* 有資料：說過視窗是 0 了。不收，FIN 排在它後面，也不能先收 */
        return;
    }
    if (s->flags & TCP_FIN) {
        c->rcv_nxt++;                  /* FIN 也佔一個序號 */
        switch (c->state) {
        case ESTABLISHED: enter(c, CLOSE_WAIT); break;
        case FIN_WAIT_1:  enter(c, CLOSING); break;      /* 我們的 FIN 還沒有人確認，他的先到了 */
        case FIN_WAIT_2:  enter(c, TIME_WAIT); break;
        default:          break;
        }
        send_ack(c);
    }
}

void tcp_input(uint32_t src, const uint8_t *p, uint32_t len) {
    const struct tcp_hdr *h = (const struct tcp_hdr *)p;
    uint32_t hlen = len < TCP_HLEN ? 0 : (h->off >> 4) * 4u;
    if (hlen < TCP_HLEN || hlen > len || sum_end(sum_add(sum_pseudo(src, NET_IP, IP_TCP, len), p, len)) != 0) {
        net_drop(&net_drops.bad_tcp);
        return;
    }
    struct seg s = { .src = src, .seq = ntohl(h->seq), .ack = ntohl(h->ack), .src_port = ntohs(h->src_port), .dst_port = ntohs(h->dst_port),
                     .flags = h->flags, .len = len - hlen + ((h->flags & TCP_SYN) != 0) + ((h->flags & TCP_FIN) != 0) };
    uint32_t flags = irq_save();
    struct tcp *c = find(src, s.src_port, s.dst_port);
    if (c) {
        process(c, &s);
    } else {
        refuse(&s);
    }
    irq_restore(flags);
}

/* ------------------------------------------------------------------ 給 socket.c */

/* 起始序號（RFC 9293 3.4.1）：時鐘每 4 微秒加一（這裡一個 tick 加 2500），再加上由四個號碼與開機時抽的一個數字算出來的一段。
 *  四個號碼一樣，後面那段就一樣，所以新的連線一定排在舊的後面；號碼不同就不同，看了一條也猜不到別條。
 *  這裡的攪拌只是示範，不是密碼學 */
static uint32_t first_seq(const struct tcp *c) {
    static uint32_t secret;
    if (!secret) {                     /* 第一條連線的那一刻，開機以來的週期數：每次開機都不一樣 */
        uint32_t hi;
        __asm__ volatile ("rdtsc" : "=a"(secret), "=d"(hi));
        secret |= 1;
    }
    uint32_t v = (secret ^ c->peer) * 2654435761u;
    v = ((v ^ v >> 15) + ((uint32_t)c->peer_port << 16 | c->local)) * 2654435761u;
    return pit_ticks() * (1000000 / 4 / PIT_HZ) + (v ^ v >> 16);
}

int tcp_connect(uint32_t ip, uint16_t port, uint16_t local, struct tcp **out) {
    if (find(ip, port, local)) {
        return -EBUSY;                 /* 上一條還沒結束：四個號碼一樣的話，收到的封包分不出是誰的 */
    }
    struct tcp *c = claim();
    if (!c) {
        return -ENOBUFS;
    }
    *c = (struct tcp){ .state = SYN_SENT, .held = 1, .peer = ip, .peer_port = port, .local = local };
    c->snd_una = first_seq(c);
    c->snd_nxt = c->snd_una + 1;       /* SYN 佔一個序號 */
    *out = c;                          /* 先佔住這一格再送：問 MAC 會睡，那時別人也會來找空的 */
    uint8_t f[IP_SPACE + TCP_HLEN];
    fill(f, ip, local, port, TCP_SYN, c->snd_una, 0);
    int e = ip_send(ip, IP_TCP, f, TCP_HLEN);   /* 可能睡著（問 MAC）*/
    if (e == 0) {
        if (c->state == SYN_SENT) arm(c, GIVE_UP);
        while (!c->opened && c->state != CLOSED && e == 0) {
            e = sleep_on_intr(&c->changed);
        }
        e = c->opened ? 0 : c->state == CLOSED ? c->error : e;
    }
    if (e) {
        *out = 0;
        tcp_close(c);
    }
    return e;
}

int tcp_read_end(struct tcp *c, uint32_t timeout) {
    uint32_t give_up = pit_ticks() + timeout;
    while (c->state == SYN_SENT || c->state == SYN_RCVD || c->state == ESTABLISHED) {   /* 還沒連上：別的行程正在 connect */
        int e = timeout ? sleep_on_until(&c->changed, give_up) : sleep_on_intr(&c->changed);
        if (e && c->state != CLOSED && c->state != CLOSE_WAIT) return e;
    }
    return c->state == CLOSED ? c->error : 0;
}

void tcp_close(struct tcp *c) {
    uint32_t flags = irq_save();       /* pid 0 拆行程的時候中斷是開著的 */
    c->held = 0;
    if (c->state == SYN_SENT) {
        die(c, 0);                     /* 對方還不知道有這條連線：不用說再見 */
    } else if (c->state == SYN_RCVD || c->state == ESTABLISHED || c->state == CLOSE_WAIT) {
        send(c, TCP_FIN | TCP_ACK, c->snd_nxt++);
        enter(c, c->state == CLOSE_WAIT ? LAST_ACK : FIN_WAIT_1);
    }
    irq_restore(flags);
}

int tcp_list(uint32_t i, struct connent *out) {
    const struct tcp *c = &table[i];
    if (i >= TCP_MAX || c->state == CLOSED) {
        return 0;
    }
    const char *name = state_name[c->state];
    *out = (struct connent){ .local = c->local, .peer = c->peer, .peer_port = c->peer_port };
    for (int k = 0; name[k]; k++) {
        out->state[k] = name[k];
    }
    return 1;
}
