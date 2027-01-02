/* =============================================================================
 * tcp.c — TCP：連線的狀態（Step 44）、資料（Step 45）、重送（Step 46）、等人來連（Step 48）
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
 * 【兩個環】每條連線一個傳送環、一個接收環（Step 45）。一個 byte 在環裡的位置就是它的序號除以環的大小的餘數，
 *  所以不用另外記位置，記序號就好。這是程式與封包之間唯一的接點：程式一次寫多少、封包一次裝多少，互不相干。
 *      傳送環  snd_una ……送出去、還沒確認…… snd_nxt ……還沒送…… snd_end      寫的人往右推 snd_end
 *      接收環  rcv_read ……收到、還沒讀…… rcv_nxt ……還放得下（視窗）……        讀的人往右推 rcv_read
 *
 * 【誰和誰同時動】表由大鎖保護。system call 關著中斷跑；netd 開著中斷跑，所以它進來的每一條路自己關。
 *  會睡的只有 connect（問 MAC、等回答）、read 與 write；睡著的時候程式還拿著 fd，那一格不會被別人拿走。
 *
 * 【時間】每一條連線最多在等一個期限。到期的事由 netd 做；期限是 system call 設的時候，netd 可能已經睡了，
 *  而且睡得比新的期限久，所以要叫醒它（arm）。
 *
 * 【掉了怎麼辦】沒有人會說封包掉了，只能等太久沒有回音就當它掉了（Step 46）：等多久用量的，逾時一次就加倍。
 *  對方連說三次「我還在等第 N 號」，就不用等到逾時。掉封包多半是路上塞車，所以重送的時候也送少一點（cwnd）。
 *  送出去還沒確認的都在傳送環裡，重送就是 snd_nxt 退回 snd_una 再送一次；snd_max 記著送到過哪裡，不會退。
 *  後面的先到，先放進接收環它該在的位置，另外記下是哪幾段（later）；前面的補上了就一起算收到。
 *
 * 【等人來連】聽的那一個（struct listener）只有一個 port，不是連線，永遠不會有資料（Step 48）。有人送 SYN 來，就開一條新的
 *  連線：SYN_RCVD ──ACK──▶ ESTABLISHED，握手全部在這裡做完，程式不用醒著。還沒有人領的連線用 from 指著它，這就是佇列；
 *  accept 領走一條，from 就清掉。佇列滿了不回 RST，當作沒收到：RST 是「沒有人在聽」，沒收到的話對方等一下會再送。
 * ========================================================================== */

#include "tcp.h"
#include "heap.h"
#include "io.h"
#include "ip.h"
#include "net.h"
#include "paging.h"
#include "pit.h"
#include "poll.h"
#include "signal.h"
#include "syscall_nr.h"
#include "process.h"
#include "task.h"
#include "uaccess.h"
#include "wait.h"

#define RTO_MIN   (1 * PIT_HZ)         /* 等多久沒有回音就重送（RFC 6298）：還沒量過的時候，也是下限 */
#define RTO_MAX   (60 * PIT_HZ)
#define RESENDS     5                  /* 連續重送幾次都沒有回音就放棄：1＋2＋4＋8＋16＋32 = 63 秒。規格建議 100 秒以上 */
#define RESENDS_SYN 3                  /* 還沒連上的：1＋2＋4＋8 = 15 秒。規格建議 3 分鐘，坐在螢幕前面的人等不了 */
#define TIME_WAIT_TICKS (60 * PIT_HZ)  /* 兩倍的封包最長壽命。規格取 2 分鐘，我們取 30 秒 */
#define FIN_WAIT_2_TICKS (60 * PIT_HZ) /* 我們關了、對方一直不關：不能永遠佔著一格 */

#define BUF       8192u                /* 每個環多大。2 的次方：位置用 & 取餘數，序號繞回 0 也接得上 */
#define MSS       (IP_MTU - IP_HLEN - TCP_HLEN)        /* 1460：一個封包最多裝幾個 byte 的資料 */
#define MSS_UNSAID 536u                /* 對方沒說的話，照規格當成 536 */
#define MSS_MIN   64u                  /* 說得比這個還小的不信：標頭都比資料大了 */
#define LATER     4                    /* 先到的資料，最多記幾段 */
#define QUEUE_MAX 8                    /* 一個 listener 最多讓幾條等人領：表的一半，總要留一些給自己連出去 */
#define CHUNK     4096u                /* write、read 一次準備多少使用者的記憶體 */

enum state { CLOSED, SYN_SENT, SYN_RCVD, ESTABLISHED, FIN_WAIT_1, FIN_WAIT_2, CLOSING, TIME_WAIT, CLOSE_WAIT, LAST_ACK };

static const char *const state_name[] = { "CLOSED", "SYN_SENT", "SYN_RCVD", "ESTABLISHED", "FIN_WAIT_1", "FIN_WAIT_2",
                                          "CLOSING", "TIME_WAIT", "CLOSE_WAIT", "LAST_ACK" };

static struct listener {               /* port 0 = 空的格子 */
    uint16_t port;
    int      most;                     /* 還沒有人領的，最多幾條 */
    struct wait_queue comers;          /* 睡在 accept 的 */
} listening[LISTEN_MAX];

struct tcp {                           /* CLOSED、沒有 fd 指著它、也沒有人睡在上面 = 空的格子 */
    enum state state;
    int      held;                     /* 1 = 還有 fd 指著它 */
    int      asleep;                   /* 幾個行程睡在 read、write 裡：醒來還會看這一格 */
    int      opened;                   /* 1 = 連上過 */
    int      error;                    /* 為什麼變成 CLOSED：-errno */
    uint32_t peer;
    uint16_t peer_port, local;
    struct rings *r;                   /* 兩個環，從 heap 拿；不會再收送資料的時候是 0 */
    uint32_t snd_una, snd_nxt;         /* 對方確認到哪裡；下一個要送的序號 */
    uint32_t snd_max;                  /* 送到過哪裡：重送的時候 snd_nxt 會退回去，這個不會 */
    uint32_t snd_end;                  /* 程式寫到哪裡；FIN 排在這裡 */
    uint32_t snd_wnd;                  /* 對方放得下多少，從 snd_una 算起 */
    uint32_t mss;                      /* 對方一個封包收得下多少 */
    uint32_t rcv_nxt;                  /* 下一個要收的序號 */
    uint32_t rcv_read;                 /* 程式讀到哪裡 */
    uint32_t rcv_told;                 /* 跟對方說過，可以送到這一號之前 */
    int      fin;                      /* 1 = 程式關了：資料送完就送 FIN */
    struct { uint32_t from, to; } later[LATER];   /* 先到的幾段，已經在接收環裡。from == to = 空的 */
    int      fin_seen;                 /* 1 = 對方的 FIN 到了，是 fin_seq 那一號；前面可能還有沒到的 */
    uint32_t fin_seq;
    int      ended;                    /* 1 = 前面的都到齊了，對方真的說完了：接收環讀完就是檔尾 */
    int      timed;                    /* 1 = 在等 deadline 這個 tick */
    uint32_t deadline;
    uint32_t rto;                      /* 等幾個 tick 沒有回音就重送 */
    uint32_t srtt, rttvar;             /* 來回一趟的平均（存 8 倍）與變動（存 4 倍），單位是 tick；0 = 還沒量過 */
    int      timing;                   /* 1 = 正在量：timed_at 那個 tick 送出了 timed_seq */
    uint32_t timed_seq, timed_at;
    int      tries;                    /* 連續逾時幾次了 */
    uint32_t cwnd, ssthresh;           /* 路上最多放多少；到了 ssthresh 就慢慢加 */
    int      dups;                     /* 連續收到幾個一樣的 ACK */
    int      mending;                  /* 1 = 正在補洞：對方確認到 recover 才算補完 */
    uint32_t recover;
    struct wait_queue changed;         /* 狀態變了就叫醒睡在這裡的人 */
    struct listener *from;             /* 從哪裡來的、還沒有人領（held 是 1：佇列拿著它）；0 = 不在佇列裡 */
    uint32_t came;                     /* 第幾個來的：先來的先領 */
};

struct rings {
    uint8_t snd[BUF], rcv[BUF];
};

static struct tcp table[TCP_MAX];

struct seg {                           /* 收到的一段，已經換成自己的 byte 順序 */
    uint32_t src, seq, ack, len;       /* len：佔幾個序號（SYN 與 FIN 也算）*/
    uint16_t src_port, dst_port;
    uint8_t  flags;
    uint32_t window;
    const uint8_t *data;               /* SYN 不帶資料，所以 data 的第一個 byte 就是 seq 那一號 */
    const uint8_t *options;
    uint32_t options_len;
};

/* ------------------------------------------------------------------ 送 */

/* f 的前 IP_SPACE bytes 之後是 TCP 標頭，再來 len bytes（選項與資料）已經放好了 */
static void fill(uint8_t *f, uint32_t dst, uint16_t local, uint16_t port, uint8_t flags, uint32_t seq, uint32_t ack, uint32_t window, uint32_t opts, uint32_t len) {
    struct tcp_hdr *h = (struct tcp_hdr *)(f + IP_SPACE);
    *h = (struct tcp_hdr){ .src_port = htons(local), .dst_port = htons(port), .seq = htonl(seq), .ack = htonl(ack),
                           .off = (uint8_t)((TCP_HLEN + opts) / 4 << 4), .flags = flags, .window = htons((uint16_t)window) };
    h->sum = sum_end(sum_add(sum_pseudo(NET_IP, dst, IP_TCP, TCP_HLEN + len), h, TCP_HLEN + len));
}

/* 這一刻可以跟對方說的視窗：接收環還空著多少。只多空出一點點的時候照舊，不說：
 *  一說，對方就送一個很小的封包來填，之後每個封包都那麼小。說出去的不能收回來，所以只會往右 */
static uint32_t window(struct tcp *c) {
    uint32_t edge = c->rcv_read + BUF;
    if (edge - c->rcv_told >= MSS) {
        c->rcv_told = edge;
    }
    return c->rcv_told - c->rcv_nxt;
}

/* 送一段：從 seq 起 len bytes，從傳送環抄。不會睡；送不出去就當成掉在路上 */
static void send(struct tcp *c, uint8_t flags, uint32_t seq, uint32_t len) {
    static uint8_t f[IP_SPACE + TCP_HLEN + MSS];   /* 大家輪流用：呼叫的人都關著中斷、拿著大鎖，送完才放 */
    uint8_t *p = f + IP_SPACE + TCP_HLEN;
    uint32_t opts = 0;
    if (flags & TCP_SYN) {             /* 只有 SYN 可以說：我一個封包收得下多少 */
        p[0] = 2;
        p[1] = 4;
        p[2] = MSS >> 8;
        p[3] = MSS & 0xFF;
        opts = len = 4;
    } else {
        for (uint32_t i = 0; i < len; i++) p[i] = c->r->snd[(seq + i) & (BUF - 1)];
    }
    fill(f, c->peer, c->local, c->peer_port, flags, seq, flags & TCP_ACK ? c->rcv_nxt : 0, c->ended ? 0 : window(c), opts, len);
    ip_reply(c->peer, IP_TCP, f, TCP_HLEN + len);
}

/* 不帶資料的封包用哪一號：對方在等的那一號，不然他會當成舊的，連裡面的確認都不看。
 *  重送的時候 snd_nxt 退回去了，不能用它；視窗是 0 的時候，拿去問的那個 byte 他沒有收，不能算 */
static uint32_t bare_seq(const struct tcp *c) {
    return c->snd_wnd ? c->snd_max : c->snd_una;
}

static void send_ack(struct tcp *c) {
    send(c, TCP_ACK, bare_seq(c), 0);
}

static int all_sent(const struct tcp *c) {
    return c->snd_nxt == c->snd_end + (uint32_t)c->fin;
}

/* 這條連線有變化：在等它的、與同時等好幾個 fd 的（Step 55）都叫醒 */
static void tell(struct tcp *c) {
    wake_all(&c->changed);
    poll_changed();
}

static void arm(struct tcp *c, uint32_t ticks);

/* 該不該計時：有東西在路上，或有東西想送而送不出去（對方的視窗是 0）。已經在計時就不動它，
 *  有進展的時候 process_ack 會先關掉，讓它從頭算 */
static void watch(struct tcp *c) {
    if (c->state == CLOSED || c->state == FIN_WAIT_2 || c->state == TIME_WAIT) {
        return;                        /* 這些等的是別的 */
    }
    if (!c->timed && (c->snd_max != c->snd_una || !all_sent(c))) {
        arm(c, c->rto);
    }
}

/* 從 seq 起送 n 個，是最後一段而且程式關了就帶 FIN。回傳下一個序號。新的、重送的都走這裡 */
static uint32_t emit(struct tcp *c, uint32_t seq, uint32_t n) {
    int last = seq + n == c->snd_end, fin = last && c->fin;
    uint32_t next = seq + n + (uint32_t)fin;
    if (seq == c->snd_max && !c->timing) {   /* 只量第一次送的：重送過的，分不出回音是回答哪一次 */
        c->timing = 1;
        c->timed_seq = seq;
        c->timed_at = pit_ticks();
    }
    if ((int32_t)(next - c->snd_max) > 0) {
        c->snd_max = next;
    }
    send(c, (uint8_t)(TCP_ACK | (n && last ? TCP_PSH : 0) | (fin ? TCP_FIN : 0)), seq, n);
    return next;
}

/* 把現在可以送的都送出去：還沒送的、放得下的（對方的視窗與 cwnd）、一個封包裝得下的，三個取最小。最後輪到 FIN。
 *  probe：視窗是 0 也送一個 byte 去問。回傳有沒有送出東西：有的話 ACK 已經帶在上面，不用另外送 */
static int output(struct tcp *c, int probe) {
    int sent = 0;
    if (c->state != ESTABLISHED && c->state != CLOSE_WAIT && c->state != FIN_WAIT_1 && c->state != CLOSING && c->state != LAST_ACK) {
        return 0;
    }
    while (!all_sent(c)) {
        uint32_t flying = c->snd_nxt - c->snd_una, left = c->snd_end - c->snd_nxt;
        uint32_t most = c->snd_wnd < c->cwnd ? c->snd_wnd : c->cwnd, room = most > flying ? most - flying : 0;
        uint32_t n = left < c->mss ? left : c->mss;
        if (n > room) {
            n = flying ? 0 : room ? room : (uint32_t)probe;   /* 只剩一點點空位：等路上的都到了再說，不要把資料切得很碎 */
        }
        if (n == 0 && left) {
            break;
        }
        c->snd_nxt = emit(c, c->snd_nxt, n);
        sent = 1;
    }
    watch(c);
    return sent;
}

/* 補最前面那一段。後面的對方可能都有了，所以只補這一段 */
static void resend_first(struct tcp *c) {
    uint32_t left = c->snd_end - c->snd_una, next = emit(c, c->snd_una, left < c->mss ? left : c->mss);
    c->timing = 0;
    if ((int32_t)(next - c->snd_nxt) > 0) {
        c->snd_nxt = next;
    }
}

/* 掉封包了：路上大概塞車，以後最多放到剛才的一半 */
static void slow_down(struct tcp *c) {
    uint32_t half = (c->snd_max - c->snd_una) / 2;
    c->ssthresh = half > 2 * c->mss ? half : 2 * c->mss;
    c->recover = c->snd_max;
}

/* 「沒有這條連線」。序號要用對方認得的，不然他不會理：他確認過第幾號，就用那一號；
 *  他什麼都沒確認（第一個 SYN），就用 0，改成確認他送的 */
static void refuse(const struct seg *s) {
    uint8_t f[IP_SPACE + TCP_HLEN];
    if (s->flags & TCP_RST) {
        return;                        /* 兩邊互相說「沒有」就停不下來了 */
    }
    if (s->flags & TCP_ACK) {
        fill(f, s->src, s->dst_port, s->src_port, TCP_RST, s->ack, 0, 0, 0, 0);
    } else {
        fill(f, s->src, s->dst_port, s->src_port, TCP_RST | TCP_ACK, 0, s->seq + s->len, 0, 0, 0);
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
        if (c->state == CLOSED && !c->held && !c->asleep) return c;
        if (c->state == TIME_WAIT && !c->held && (!best || (int32_t)(c->deadline - best->deadline) < 0)) best = c;
    }
    return best;
}

static void enter(struct tcp *c, enum state s) {
    c->state = s;
    c->opened |= s == ESTABLISHED;
    if (s == TIME_WAIT || (s == CLOSED && !c->held)) {   /* 不會再有資料了。還有 fd 的話，收到的可能還沒讀 */
        kfree(c->r);
        c->r = 0;
    }
    if (s == CLOSED) c->timed = 0;
    if (s == TIME_WAIT) arm(c, TIME_WAIT_TICKS);
    if (s == FIN_WAIT_2) arm(c, FIN_WAIT_2_TICKS);
    tell(c);
}

/* 我們要切掉：說一聲，就當作沒有這條連線了 */
static void die(struct tcp *c, int error);
static void cut(struct tcp *c, int error) {
    send(c, TCP_RST | TCP_ACK, bare_seq(c), 0);
    die(c, error);
}

static void die(struct tcp *c, int error) {
    c->error = error;
    if (c->from) {                     /* 還沒有人領就斷了：沒有人知道它來過 */
        c->from = 0;
        c->held = 0;
    }
    enter(c, CLOSED);
}

/* 等太久沒有回音：從對方確認到的地方再送一次，而且等久一點、送少一點 */
static void timeout(struct tcp *c) {
    c->timed = 0;
    if (c->state == TIME_WAIT || c->state == FIN_WAIT_2) {
        die(c, 0);                     /* 該等的都等滿了 */
        return;
    }
    int syn = c->state == SYN_SENT || c->state == SYN_RCVD;
    if (++c->tries > (syn ? RESENDS_SYN : RESENDS)) {
        if (syn) die(c, -ETIMEDOUT); else cut(c, -ETIMEDOUT);
        return;
    }
    c->rto = c->rto * 2 < RTO_MAX ? c->rto * 2 : RTO_MAX;
    c->timing = 0;
    if (syn) {
        send(c, c->state == SYN_SENT ? TCP_SYN : TCP_SYN | TCP_ACK, c->snd_una, 0);
        watch(c);
        return;
    }
    if (c->snd_wnd) {                  /* 視窗是 0 的時候，沒有回音不是因為塞車 */
        slow_down(c);                  /* 連續逾時不會越砍越小：路上的還是同樣那些 */
        c->cwnd = c->mss;
    }
    c->mending = c->dups = 0;
    c->snd_nxt = c->snd_una;
    output(c, 1);
}

void tcp_expire(void) {
    uint32_t flags = irq_save();
    for (int i = 0; i < TCP_MAX; i++) {
        if (table[i].timed && tick_due(table[i].deadline)) {
            timeout(&table[i]);
        }
    }
    irq_restore(flags);
}

/* ------------------------------------------------------------------ 收 */

/* 對方在 SYN 裡說一個封包收得下多少（MSS，種類 2）。選項一個接一個：0 結束、1 墊空格，其他的第二個 byte 是長度 */
static uint32_t their_mss(const struct seg *s) {
    const uint8_t *o = s->options;
    for (uint32_t i = 0; i < s->options_len && o[i] != 0; ) {
        uint32_t left = s->options_len - i, size = o[i] == 1 ? 1 : left < 2 ? 0 : o[i + 1];
        if (size == 0 || size > left || (size == 1 && o[i] != 1)) {
            break;                     /* 長度是亂寫的：後面的都不能信 */
        }
        if (o[i] == 2 && size == 4) {
            uint32_t mss = (uint32_t)o[i + 2] << 8 | o[i + 3];
            return mss < MSS_MIN ? MSS_MIN : mss > MSS ? MSS : mss;
        }
        i += size;
    }
    return MSS_UNSAID;
}

/* 現在該等多久：平均加四倍的變動（RFC 6298）；還沒量過就是下限 */
static void settle(struct tcp *c) {
    uint32_t rto = c->srtt / 8 + (c->rttvar ? c->rttvar : 1);
    c->rto = rto < RTO_MIN ? RTO_MIN : rto > RTO_MAX ? RTO_MAX : rto;
}

/* 量到一趟 ticks：平均往新的靠八分之一，變動往新的靠四分之一 */
static void measure(struct tcp *c, uint32_t ticks) {
    ticks++;                           /* 不到一個 tick 也算一個 */
    if (c->srtt == 0) {
        c->srtt = ticks * 8;
        c->rttvar = ticks * 2;         /* 第一次：變動當成一半 */
    } else {
        uint32_t mean = c->srtt / 8, off = mean > ticks ? mean - ticks : ticks - mean;
        c->rttvar += off - c->rttvar / 4;
        c->srtt += ticks - mean;
    }
    settle(c);
}

/* 對方確認到 ack 了：有進展 */
static void heard(struct tcp *c, uint32_t ack) {
    if (c->timing && (int32_t)(ack - c->timed_seq) > 0) {
        c->timing = 0;
        measure(c, pit_ticks() - c->timed_at);
    }
    c->snd_una = ack;                  /* 傳送環的這一段現在才空出來：在那之前都可能要重送 */
    if ((int32_t)(c->snd_nxt - ack) < 0) {
        c->snd_nxt = ack;              /* 退回去重送到一半，原來後面的他早就有了 */
    }
    if (c->state != SYN_SENT && c->state != SYN_RCVD) c->tries = 0;
    if (!c->mending && (int32_t)(ack - c->recover) > 0) {
        c->recover = ack;              /* 跟著走：落後超過 2 GB 的話，相減會變成負的 */
    }
    c->dups = 0;
    c->timed = 0;                      /* 還有在路上的話，等一下從頭計時 */
}

/* 連上了：可以送資料了。SYN 掉過的話，路不太好，從一個封包開始，也等久一點 */
static void opened(struct tcp *c) {
    c->cwnd = c->tries ? c->mss : 3 * c->mss;
    if (c->tries) c->rto = 3 * PIT_HZ;
    c->ssthresh = BUF;
    c->tries = 0;
    enter(c, ESTABLISHED);
    if (c->from) {
        wake_all(&c->from->comers);
        poll_changed();
    }
}

static void process_syn_sent(struct tcp *c, const struct seg *s) {
    int answers = (s->flags & TCP_ACK) && s->ack == c->snd_nxt;
    if ((s->flags & TCP_ACK) && !answers) {
        refuse(s);                     /* 回答的不是我們的 SYN：上一條連線遲到的 */
    } else if (s->flags & TCP_RST) {
        if (answers) die(c, -ECONNREFUSED);   /* 沒有確認我們的 SYN 就不算：誰都能寄一個來 */
    } else if (s->flags & TCP_SYN) {
        c->rcv_nxt = c->rcv_read = c->rcv_told = s->seq + 1;   /* SYN 佔一個序號 */
        c->mss = their_mss(s);
        c->snd_wnd = s->window;
        if (answers) {
            heard(c, s->ack);
            opened(c);
            watch(c);
            send_ack(c);
        } else {                       /* 兩邊同時打招呼，在路上交錯（自己連自己就是這樣）*/
            enter(c, SYN_RCVD);
            send(c, TCP_SYN | TCP_ACK, c->snd_una, 0);
        }
    }
}

/* 對方確認到 s->ack 了，也說了現在的視窗。回 0：不用再看這個封包 */
static int process_ack(struct tcp *c, const struct seg *s) {
    if ((int32_t)(s->ack - c->snd_max) > 0) {   /* 確認了還沒送的 */
        if (c->state == SYN_RCVD) refuse(s); else send_ack(c);
        return 0;
    }
    int news = (int32_t)(s->ack - c->snd_una) > 0;
    if (news) {
        uint32_t more = s->ack - c->snd_una;
        heard(c, s->ack);
        if (c->state != SYN_RCVD) {
            if (c->mending && (int32_t)(s->ack - c->recover) < 0) {
                resend_first(c);       /* 補了一個，還沒有到當初掉封包的地方：下一個洞就在這裡 */
            } else if (c->mending) {
                c->mending = 0;
                c->cwnd = c->ssthresh;
            } else if (c->cwnd < BUF) {   /* 沒有掉：慢慢多放一點。一開始每個 ACK 加一個封包，後來每一趟加一個 */
                c->cwnd += c->cwnd >= c->ssthresh ? c->mss * c->mss / c->cwnd : more < c->mss ? more : c->mss;
            }
        }
        tell(c);
    } else if (s->ack == c->snd_una && s->len == 0 && s->window == c->snd_wnd && c->snd_max != c->snd_una) {
        /* 一樣的 ACK：後面的到了，前面的沒到。一兩個可能只是先後顛倒，三個就是掉了 */
        if (++c->dups == 3 && !c->mending && (int32_t)(c->snd_una - c->recover) >= 0) {
            slow_down(c);
            c->cwnd = c->ssthresh;
            c->mending = 1;
            resend_first(c);
        }
    }
    if (s->ack == c->snd_una) {        /* 確認到更早的那些是晚到的，說的是以前的事：不聽 */
        if (!c->snd_wnd && s->window && c->state != FIN_WAIT_2 && c->state != TIME_WAIT) {   /* 視窗打開了（那兩個沒有東西要送了，期限等的是別的）。拿去問的那個 byte 他沒有收，從那裡重新送；問了幾次、問了多久都不算 */
            c->snd_nxt = c->snd_una;
            c->tries = c->timed = c->timing = 0;
            settle(c);
        }
        if (!s->window && c->held) c->tries = 0;   /* 放不下，可是他還在：一直問下去。程式已經不在的，就只問到 RESENDS 次 */
        c->snd_wnd = s->window;
    }
    if (news && c->state == SYN_RCVD) {
        opened(c);
    } else if (news && c->fin && c->snd_una == c->snd_end + 1) {   /* 確認到 FIN 了 */
        switch (c->state) {
        case FIN_WAIT_1: enter(c, FIN_WAIT_2); break;
        case CLOSING:    enter(c, TIME_WAIT); break;
        case LAST_ACK:   die(c, 0); return 0;
        default:         break;
        }
    }
    return c->state != SYN_RCVD;       /* 還沒有人確認我們的 SYN：後面的先不看 */
}

/* 記下 from 到 to 先到了；和記過的碰在一起就併成一段，所以記著的幾段之間一定有洞。沒有格子回 0：不收，對方會再送 */
static int keep(struct tcp *c, uint32_t from, uint32_t to) {
    int spare = -1;
    for (int i = 0; i < LATER; i++) {
        uint32_t f = c->later[i].from, t = c->later[i].to;
        if (f != t && (int32_t)(from - t) <= 0 && (int32_t)(f - to) <= 0) {
            if ((int32_t)(f - from) < 0) from = f;
            if ((int32_t)(t - to) > 0) to = t;
            c->later[i].from = c->later[i].to = 0;
        }
    }
    for (int i = 0; i < LATER; i++) {
        if (c->later[i].from == c->later[i].to) spare = i;
    }
    if (spare < 0) return 0;
    c->later[spare].from = from;
    c->later[spare].to = to;
    return 1;
}

/* 收下從 seq 起的資料，只收說過放得下的那麼多。先到的也放在它該在的位置，等前面的補上 */
static void take(struct tcp *c, uint32_t seq, const uint8_t *data, uint32_t len) {
    uint32_t ahead = seq - c->rcv_nxt, room = c->rcv_told - seq, n = len < room ? len : room;
    if (n == 0 || (ahead && !keep(c, seq, seq + n))) {
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        c->r->rcv[(seq + i) & (BUF - 1)] = data[i];
    }
    if (ahead) {
        return;
    }
    c->rcv_nxt += n;
    for (int i = 0; i < LATER; i++) {
        uint32_t f = c->later[i].from, t = c->later[i].to;
        if (f != t && (int32_t)(f - c->rcv_nxt) <= 0) {   /* 接上了 */
            if ((int32_t)(t - c->rcv_nxt) > 0) c->rcv_nxt = t;
            c->later[i].from = c->later[i].to = 0;
        }
    }
    tell(c);
}

/* 照 RFC 9293 3.10.7 的順序：序號 → RST → SYN → ACK → 資料 → FIN */
static void process(struct tcp *c, const struct seg *s) {
    if (c->state == SYN_SENT) {
        process_syn_sent(c, s);
        return;
    }
    int32_t ahead = (int32_t)(s->seq - c->rcv_nxt);      /* 正的：前面還有幾號沒到。負的：前面幾號已經收過了 */
    uint32_t had = ahead < 0 ? (uint32_t)-ahead : 0;
    if ((ahead > 0 && (uint32_t)ahead >= c->rcv_told - c->rcv_nxt) || (had && (had >= s->len || (s->flags & TCP_SYN)))) {
        /* 超過視窗的，或整段都收過了：告訴他我們等的是第幾號 */
        if (s->flags & TCP_RST) {
            return;
        }
        if (had && (s->flags & (TCP_SYN | TCP_ACK)) == TCP_ACK) {   /* 內容收過了，上面的確認可能是新的（Step 48）：不看的話，我們會白白重送 */
            if (!process_ack(c, s)) return;
            output(c, 0);
        }
        if (c->state == TIME_WAIT && (s->flags & TCP_FIN)) {
            enter(c, TIME_WAIT);       /* 我們最後那個 ACK 掉了：再回一次，60 秒從頭算 */
        }
        if (c->state == SYN_RCVD && (s->flags & (TCP_SYN | TCP_ACK)) == TCP_SYN) {
            send(c, TCP_SYN | TCP_ACK, c->snd_una, 0);   /* 我們的 SYN＋ACK 掉了，他又問一次：只回 ACK 他看不懂 */
            return;
        }
        if (s->len || had) {
            send_ack(c);               /* 跳號、又不佔序號的不回：那是他的 ACK，不是要我們補什麼。自己連自己的時候回了，會一直回下去 */
        }
        return;
    }
    if (s->flags & TCP_RST) {
        if (ahead) {
            send_ack(c);               /* 在視窗裡、可是不是剛好那一號：真的是他的話，會再送一個對的來 */
        } else if (c->state != TIME_WAIT) {   /* 已經好好結束的，不用再被打斷 */
            die(c, c->state == SYN_RCVD ? -ECONNREFUSED : -ECONNRESET);
        }
        return;
    }
    if ((s->flags & TCP_SYN) || !(s->flags & TCP_ACK)) {
        if (s->flags & TCP_SYN) send_ack(c);
        return;
    }
    if (!process_ack(c, s)) {
        return;
    }
    uint32_t fin = (s->flags & TCP_FIN) != 0, len = s->len - fin - had;   /* 還沒收過的資料有幾個 byte */
    if (len && !c->ended) {
        if (!c->held) {
            cut(c, 0);                 /* 程式早就關了，沒有人會來讀 */
            return;
        }
        take(c, s->seq + had, s->data + had, len);
    }
    if (fin) {
        c->fin_seen = 1;
        c->fin_seq = s->seq + s->len - 1;
    }
    if (c->fin_seen && !c->ended && c->rcv_nxt == c->fin_seq) {   /* 前面的都到齊了，才輪到 FIN */
        c->rcv_nxt++;                  /* FIN 也佔一個序號 */
        c->ended = 1;
        switch (c->state) {
        case ESTABLISHED: enter(c, CLOSE_WAIT); break;
        case FIN_WAIT_1:  enter(c, CLOSING); break;      /* 我們的 FIN 還沒有人確認，他的先到了 */
        case FIN_WAIT_2:  enter(c, TIME_WAIT); break;
        default:          break;
        }
    }
    if ((!output(c, 0) || ahead) && s->len) {
        send_ack(c);                   /* 佔了序號的都要回：馬上回，不等也不湊。跳號的一定單獨回，對方數的就是這個 */
    }
}

/* ------------------------------------------------------------------ 等人來連 */

static uint32_t first_seq(const struct tcp *c);

static struct listener *listener_at(uint16_t port) {
    for (int i = 0; i < LISTEN_MAX; i++) {
        if (port && listening[i].port == port) return &listening[i];
    }
    return 0;
}

/* 佇列裡有幾條。握手做到一半的也算：它們一樣佔著記憶體 */
static int queued(const struct listener *l) {
    int n = 0;
    for (int i = 0; i < TCP_MAX; i++) n += table[i].from == l;
    return n;
}

/* 有人送 SYN 來：開一條新的連線，回 SYN＋ACK。old：同樣四個號碼的上一條，在 TIME_WAIT；新的序號要排在它後面，就用它那一格。0 = 沒有 */
static void welcome(struct listener *l, const struct seg *s, struct tcp *old) {
    static uint32_t comers;
    struct rings *r = queued(l) < l->most ? kmalloc(sizeof *r) : 0;
    struct tcp *c = !r ? 0 : old ? old : claim();
    uint32_t after = old ? old->snd_max : 0;
    if (!c) {                          /* 滿了：不理他，他等一下會再送 */
        kfree(r);
        return;
    }
    *c = (struct tcp){ .state = SYN_RCVD, .held = 1, .from = l, .came = ++comers, .peer = s->src, .peer_port = s->src_port, .local = s->dst_port,
                       .r = r, .mss = their_mss(s), .snd_wnd = s->window, .rto = RTO_MIN };
    c->rcv_nxt = c->rcv_read = c->rcv_told = s->seq + 1;
    c->snd_una = first_seq(c);
    if (old && (int32_t)(c->snd_una - after) <= 0) c->snd_una = after + 1;
    c->snd_nxt = c->snd_max = c->snd_end = c->snd_una + 1;
    c->recover = c->snd_una;
    c->timing = 1;
    c->timed_seq = c->snd_una;
    c->timed_at = pit_ticks();
    send(c, TCP_SYN | TCP_ACK, c->snd_una, 0);
    watch(c);
}

int tcp_listen(uint16_t port, uint32_t most, struct listener **out) {
    for (int i = 0; i < LISTEN_MAX; i++) {
        if (!listening[i].port) {
            listening[i] = (struct listener){ .port = port, .most = most < 1 ? 1 : most > QUEUE_MAX ? QUEUE_MAX : (int)most };
            *out = &listening[i];
            return 0;
        }
    }
    return -ENOBUFS;
}

/* 領走最早連上的那一條；沒有就睡。對方可能已經說完了（CLOSE_WAIT），他送的還在，一樣要領 */
int tcp_accept(struct listener *l, struct tcp **out) {
    for (;;) {
        struct tcp *first = 0;
        for (int i = 0; i < TCP_MAX; i++) {
            struct tcp *c = &table[i];
            if (c->from == l && c->opened && (!first || (int32_t)(c->came - first->came) < 0)) first = c;
        }
        if (first) {
            first->from = 0;           /* 現在歸程式的 fd 拿著 */
            *out = first;
            return 0;
        }
        int e = sleep_on_intr(&l->comers);
        if (e) return e;
    }
}

int tcp_waiting(const struct listener *l) {
    for (int i = 0; i < TCP_MAX; i++) {
        if (table[i].from == l && table[i].opened) return 1;
    }
    return 0;
}

void tcp_unlisten(struct listener *l) {
    uint32_t flags = irq_save();
    for (int i = 0; i < TCP_MAX; i++) {
        if (table[i].from == l) cut(&table[i], 0);   /* 沒有人會來領了 */
    }
    l->port = 0;
    irq_restore(flags);
}

/* 送給不認得的連線的封包：是 SYN 而且有人在聽才理。其他的都是「沒有這條連線」*/
static void knock(const struct seg *s, struct tcp *old) {
    struct listener *l = listener_at(s->dst_port);
    if (l && (s->flags & (TCP_SYN | TCP_ACK | TCP_RST)) == TCP_SYN) {
        welcome(l, s, old);
    } else {
        refuse(s);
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
                     .window = ntohs(h->window), .data = p + hlen, .options = p + TCP_HLEN, .options_len = hlen - TCP_HLEN,
                     .flags = h->flags, .len = len - hlen + ((h->flags & TCP_SYN) != 0) + ((h->flags & TCP_FIN) != 0) };
    uint32_t flags = irq_save();
    struct tcp *c = find(src, s.src_port, s.dst_port);
    if (c && c->state == TIME_WAIT && (s.flags & (TCP_SYN | TCP_ACK | TCP_RST)) == TCP_SYN && (int32_t)(s.seq - c->rcv_nxt) > 0 && listener_at(s.dst_port)) {
        knock(&s, c);                  /* 他用同一個 port 又來了，序號排在上一條後面：上一條真的結束了，不用等滿 60 秒 */
    } else if (c) {
        process(c, &s);
    } else {
        knock(&s, 0);
    }
    irq_restore(flags);
}

/* ------------------------------------------------------------------ 給 socket.c */

/* 起始序號（RFC 9293 3.4.1）：時鐘每 4 微秒加一（這裡一個 tick 加 2500），再加上由四個號碼與開機時抽的一個數字算出來的一段。
 *  四個號碼一樣，後面那段就一樣，所以新的連線一定排在舊的後面；號碼不同就不同，看了一條也猜不到別條。
 *  這裡的攪拌只是示範，不是密碼學 */
static uint32_t secret;
static uint32_t first_seq(const struct tcp *c) {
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
    struct rings *r = kmalloc(sizeof *r);
    struct tcp *c = r ? claim() : 0;
    if (!c) {
        kfree(r);
        return r ? -ENOBUFS : -ENOMEM;
    }
    *c = (struct tcp){ .state = SYN_SENT, .held = 1, .peer = ip, .peer_port = port, .local = local, .r = r, .mss = MSS_UNSAID, .rto = RTO_MIN };
    c->snd_una = first_seq(c);
    c->snd_nxt = c->snd_max = c->snd_end = c->snd_una + 1;   /* SYN 佔一個序號 */
    c->recover = c->snd_una;
    *out = c;                          /* 先佔住這一格再送：問 MAC 會睡，那時別人也會來找空的 */
    uint8_t mac[6];
    int e = ip_ready(ip, mac);         /* 可能睡著（問 MAC）。之後每一段都用不會睡的方法送 */
    if (e == 0) {
        c->timing = 1;
        c->timed_seq = c->snd_una;
        c->timed_at = pit_ticks();
        send(c, TCP_SYN, c->snd_una, 0);
        watch(c);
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

/* 等這條連線有變化。timeout 0 = 沒有期限。睡著的時候 connect 可能失敗、把 held 放掉，所以另外記著有人在這裡 */
static int doze(struct tcp *c, uint32_t timeout, uint32_t until) {
    c->asleep++;
    int e = timeout ? sleep_on_until(&c->changed, until) : sleep_on_intr(&c->changed);
    c->asleep--;
    return e;
}

/* 還沒連上（別的行程正在 connect）的時候，read 與 write 都等它 */
static int connecting(const struct tcp *c) {
    return c->state == SYN_SENT || c->state == SYN_RCVD;
}

/* 和 pipe 一樣（Step 27、35）：使用者的頁先準備好，再看環，中間就沒有會睡的事。有多少拿多少，空的才等 */
/* 和 tcp_read、tcp_write 決定「要不要睡」的條件一樣。斷了、說完了都不用等 */
int tcp_ready(const struct tcp *c, int out) {
    if (connecting(c)) return 0;
    if (out) return (c->state != ESTABLISHED && c->state != CLOSE_WAIT) || c->snd_end - c->snd_una < BUF;
    return c->ended || c->state == CLOSED || c->rcv_nxt != c->rcv_read;
}

int tcp_read(struct tcp *c, uint32_t ubuf, uint32_t len, uint32_t timeout) {
    uint32_t done = 0, give_up = pit_ticks() + timeout;
    while (done < len) {
        uint32_t want = len - done < CHUNK ? len - done : CHUNK, have = c->rcv_nxt - (uint32_t)c->ended - c->rcv_read;
        if (have == 0 && done) {
            break;                     /* 拿光了 */
        }
        if (have && have < want) {
            want = have;               /* 後面的頁放不到東西，不用準備 */
        }
        if (user_pages_in(ubuf + done, want, 1) != 0) {
            return done ? (int)done : -EFAULT;
        }
        uint32_t left = c->rcv_nxt - (uint32_t)c->ended - c->rcv_read;
        if (left == 0 || connecting(c)) {
            if (done || c->ended) break;              /* 準備頁的時候被別的行程讀走了；或是他說完了，而且讀光了：檔尾 */
            if (c->state == CLOSED) return c->error;
            int e = doze(c, timeout, give_up);
            if (e && c->rcv_nxt == c->rcv_read && c->state != CLOSED) return e;   /* 時間到的同一刻也可能剛好有東西來 */
            continue;
        }
        uint32_t at = c->rcv_read & (BUF - 1), n = left < want ? left : want;
        if (n > BUF - at) n = BUF - at;               /* 繞過環的結尾時分兩次 */
        copy_to_user(ubuf + done, c->r->rcv + at, n);  /* 剛準備好：不會失敗、不會睡 */
        c->rcv_read += n;
        done += n;
        if (!c->ended && c->state != CLOSED && c->rcv_read + BUF - c->rcv_told >= BUF / 2) {
            send_ack(c);               /* 空出了一半以上：對方可能正在等，主動說一聲 */
        }
    }
    return (int)done;
}

/* 抄進傳送環就返回，不等對方收到。滿了才睡 */
int tcp_write(struct tcp *c, uint32_t ubuf, uint32_t len, uint32_t timeout) {
    uint32_t done = 0;
    while (done < len) {
        uint32_t want = len - done < CHUNK ? len - done : CHUNK;
        if (user_pages_in(ubuf + done, want, 0) != 0) {
            return done ? (int)done : -EFAULT;
        }
        if (!connecting(c) && c->state != ESTABLISHED && c->state != CLOSE_WAIT) {   /* 斷了。對方說完了（CLOSE_WAIT）還是可以寫 */
            if (c->error == -ETIMEDOUT) return done ? (int)done : -ETIMEDOUT;
            signal_send(task_current()->proc, SIGPIPE);
            return done ? (int)done : -EPIPE;
        }
        uint32_t room = BUF - (c->snd_end - c->snd_una);
        if (room == 0 || connecting(c)) {
            int e = doze(c, timeout, pit_ticks() + timeout);   /* 期限從上一次有空位算起：對方收得慢沒關係，一直不收才算 */
            if (e && (connecting(c) || BUF - (c->snd_end - c->snd_una) == 0) && c->state != CLOSED) return done ? (int)done : e;
            continue;                  /* 醒來從頭看：可能是有空位，也可能是斷了 */
        }
        if (want > room) want = room;
        while (want) {                 /* 繞過環的結尾時分兩次抄；抄完才送，不要因為這樣多切一個小封包 */
            uint32_t at = c->snd_end & (BUF - 1), n = want < BUF - at ? want : BUF - at;
            copy_from_user(c->r->snd + at, ubuf + done, n);
            c->snd_end += n;
            done += n;
            want -= n;
        }
        output(c, 0);
    }
    return (int)done;
}

void tcp_close(struct tcp *c) {
    uint32_t flags = irq_save();       /* pid 0 拆行程的時候中斷是開著的 */
    c->held = 0;
    if (c->state == SYN_SENT || c->state == CLOSED) {
        die(c, c->state == CLOSED ? c->error : 0);   /* 對方還不知道有這條連線，或已經斷了：不用說再見。為什麼斷的要留著，可能還有人在等 */
    } else if (c->state == SYN_RCVD || c->rcv_nxt - (uint32_t)c->ended != c->rcv_read) {
        cut(c, 0);                     /* 還沒連上就不要了；或對方送來的還沒讀完就不要了：好好說再見的話，他會以為我們都收到了 */
    } else {
        c->fin = 1;                    /* 寫進來的還沒送完也沒關係：FIN 排在最後面 */
        enter(c, c->state == CLOSE_WAIT ? LAST_ACK : FIN_WAIT_1);
        output(c, 0);
    }
    irq_restore(flags);
}

int tcp_list(uint32_t i, struct connent *out) {
    const char *name = "LISTEN";       /* 先列在聽的，再列連線 */
    if (i < LISTEN_MAX) {
        if (!listening[i].port) return 0;
        *out = (struct connent){ .local = listening[i].port };
    } else {
        const struct tcp *c = &table[i - LISTEN_MAX];
        if (i >= LISTEN_MAX + TCP_MAX || c->state == CLOSED) return 0;
        name = state_name[c->state];
        *out = (struct connent){ .local = c->local, .peer = c->peer, .peer_port = c->peer_port };
    }
    for (int k = 0; name[k]; k++) {
        out->state[k] = name[k];
    }
    return 1;
}
