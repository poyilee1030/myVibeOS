/* =============================================================================
 * test_tcp.c — 在主機上跑 kernel/tcp.c，配一條假的線與假的時鐘（Step 44）
 * =============================================================================
 *  真的對手（QEMU）守規矩，所以很多路在 QEMU 裡走不到：回答的序號不對、兩邊同時關、最後一個 ACK 掉了、表剛好滿了。
 *  這裡 tcp.c 照原樣編譯（#include 進來，所以看得到它的表），對方送什麼由測試一個一個寫；時間是假的，等 60 秒不用真的等。
 *  netd 也照真的演：睡著的時候只記得睡下去那一刻的期限，沒有人叫就不會提早醒。
 *  用法：make tcp-test
 * ========================================================================== */
#define size_t kernel_size_t          /* kernel 的 types.h 自己定義 size_t，和主機的不一樣大 */
#include "../../kernel/tcp.c"
#undef size_t
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HIM IP4(10, 0, 2, 2)
#define OTHER IP4(10, 0, 2, 3)

/* 第 i 個 byte 該是什麼：錯開一個封包、一個環的大小也看得出來 */
static uint8_t pat(uint32_t i) { return (uint8_t)(i * 31 + (i >> 8) * 17 + (i >> 16)); }

struct net_stats net_drops;
static uint32_t now;
static int failed, woken, netd_timed, interrupt_at;
static uint32_t netd_until;
static const char *testing;
static void (*each_tick)(void);        /* 有人在睡的時候，每一個 tick 叫一次：測試在這裡演對方 */

static struct { uint32_t dst; struct tcp_hdr h; uint32_t len; uint8_t data[1500]; } sent[4096];
static int nsent, seen;                /* 送了幾個；測試看到第幾個了 */
static int unreachable;

#define CHECK(x) ((x) ? (void)0 : (void)(failed++, printf("FAIL %s：%s（第 %d 行）\n", testing, #x, __LINE__)))

/* ------------------------------------------------------------------ 假的 kernel */
uint32_t pit_ticks(void) { return now; }
void net_drop(uint32_t *counter) { (*counter)++; }
void net_wake(void) { netd_timed = tcp_deadline(&netd_until); }
static struct wait_queue *sleeping;    /* 睡在哪一條上：叫別條的，叫不醒 */
void wake_all(struct wait_queue *q) { woken |= q == sleeping; }
void poll_changed(void) { }                                            /* 同時等好幾個 fd 的（poll.c）：這裡沒有 */

static uint32_t add(uint32_t sum, const void *p, uint32_t len) {       /* 自己寫一份，不用 ip.c 的 */
    const uint8_t *b = p;
    for (uint32_t i = 0; i < len; i++) sum += i % 2 ? (uint32_t)b[i] << 8 : b[i];
    return sum;
}
uint32_t sum_add(uint32_t sum, const void *p, uint32_t len) { return add(sum, p, len); }
uint16_t sum_end(uint32_t sum) {
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)~sum;
}
uint32_t sum_pseudo(uint32_t src, uint32_t dst, int proto, uint32_t len) {
    uint32_t h[3] = { htonl(src), htonl(dst), htonl((uint32_t)proto << 16 | len) };
    return add(0, h, 12);
}

static void lossy(const uint8_t *p, uint32_t len);
int ip_reply(uint32_t dst, int proto, uint8_t *frame, uint32_t len) {
    uint8_t *p = frame + IP_SPACE;
    if (dst == NET_IP) {
        lossy(p, len);
        return 0;
    }
    CHECK(proto == IP_TCP && len >= TCP_HLEN && nsent < 4096);
    CHECK(sum_end(add(sum_pseudo(NET_IP, dst, IP_TCP, len), p, len)) == 0);
    sent[nsent].dst = dst;
    memcpy(&sent[nsent].h, p, TCP_HLEN);
    uint32_t hlen = (sent[nsent].h.off >> 4) * 4u;
    sent[nsent].len = len - hlen;
    memcpy(sent[nsent++].data, p + hlen, len - hlen);
    return 0;
}

/* 使用者的記憶體：ubuf 就是這裡的第幾格。壞的指標是 BAD 以上 */
#define BAD 0x10000000u
static uint8_t user[300000];
static int given, pipes;               /* kmalloc 出去還沒還的；送過幾個 SIGPIPE */
static void (*paging)(void);          /* 準備頁會睡（可能要讀磁碟）：那時候別人做了什麼，演一次 */
int user_pages_in(uint32_t addr, uint32_t len, int write) {
    void (*meanwhile)(void) = paging;
    (void)write;
    paging = 0;
    if (meanwhile) meanwhile();
    return addr + len <= sizeof user ? 0 : -1;
}
int copy_to_user(uint32_t to, const void *from, uint32_t len) { return memcpy(user + to, from, len), 0; }
int copy_from_user(void *to, uint32_t from, uint32_t len) { return memcpy(to, user + from, len), 0; }
void *kmalloc(uint32_t n) { given++; return malloc(n); }
void kfree(void *p) { given -= p != 0; free(p); }
struct task *task_current(void) { static struct task me; return &me; }
void signal_send(struct process *p, int sig) { (void)p; pipes += sig == SIGPIPE; }
int ip_ready(uint32_t dst, uint8_t mac[6]) { (void)dst; (void)mac; return unreachable ? -EHOSTUNREACH : 0; }

/* 過一個 tick；netd 自己的期限到了才會去看（net_wake 會更新它記得的期限）*/
static void tick(void) {
    now++;
    if (netd_timed && (int32_t)(now - netd_until) >= 0) {
        tcp_expire();
        netd_timed = tcp_deadline(&netd_until);
    }
}
static void pass(uint32_t ticks) { while (ticks--) tick(); }

int sleep_on_until(struct wait_queue *q, unsigned until) {
    sleeping = q;
    for (int i = 0; i < 1000000; i++) {
        if ((int32_t)(now - until) >= 0) return -ETIMEDOUT;
        if (interrupt_at && now >= (uint32_t)interrupt_at) return interrupt_at = 0, -EINTR;
        woken = 0;
        if (each_tick) each_tick();
        if (woken) return 0;
        tick();
        if (woken) return 0;
    }
    printf("FAIL %s：睡著之後沒有人叫醒\n", testing);
    exit(1);
}
int sleep_on_intr(struct wait_queue *q) { return sleep_on_until(q, now + 0x40000000); }

/* ------------------------------------------------------------------ 對方 */
static uint16_t local = 50000;         /* 這一條連線我們的 port */
static uint32_t iss, irs;              /* 我們的、對方的起始序號 */
static uint16_t his_window;            /* 他每個封包都說的視窗 */
static uint8_t his_options[8];         /* 他的 SYN 帶的選項 */
static uint32_t his_options_len;

/* src:sport 寄來一段。內容放在剛好那麼大的記憶體裡：多讀一個 byte，sanitizer 就會說 */
static void from(uint32_t src, uint16_t sport, uint8_t flags, uint32_t seq, uint32_t ack, uint32_t len) {
    uint32_t opts = flags & TCP_SYN ? his_options_len : 0;
    uint8_t *m = calloc(1, TCP_HLEN + opts + len);
    struct tcp_hdr *h = (struct tcp_hdr *)m;
    *h = (struct tcp_hdr){ .src_port = htons(sport), .dst_port = htons(local), .seq = htonl(seq), .ack = htonl(ack), .off = (uint8_t)((TCP_HLEN + opts) / 4 << 4),
                           .flags = flags, .window = htons(his_window) };
    memcpy(m + TCP_HLEN, his_options, opts);
    for (uint32_t i = 0; i < len; i++) m[TCP_HLEN + opts + i] = pat(seq - irs - 1 + i);
    len += opts;
    h->sum = sum_end(add(sum_pseudo(src, NET_IP, IP_TCP, TCP_HLEN + len), m, TCP_HLEN + len));
    tcp_input(src, m, TCP_HLEN + len);
    free(m);
}
static void give(uint8_t flags, uint32_t seq, uint32_t ack) { from(HIM, 80, flags, seq, ack, 0); }

/* 下一個送出去的是不是這樣 */
static int next_is(uint8_t flags, uint32_t seq, uint32_t ack) {
    if (seen >= nsent) {
        printf("     （沒有送出任何東西）\n");
        return 0;
    }
    struct tcp_hdr *h = &sent[seen].h;
    int ok = h->flags == flags && ntohl(h->seq) == seq && ntohl(h->ack) == ack && ntohs(h->src_port) == local;
    if (!ok) printf("     （送出的是 旗標 %#x 序號 %u 確認 %u）\n", h->flags, ntohl(h->seq), ntohl(h->ack));
    seen++;
    return ok;
}
static int quiet(void) { return seen == nsent; }

static void accept_it(void) {
    if (seen == nsent) return;
    iss = ntohl(sent[nsent - 1].h.seq);
    CHECK(next_is(TCP_SYN, iss, 0) && sent[seen - 1].len == 0);
    give(TCP_SYN | TCP_ACK, irs, iss + 1);
    CHECK(next_is(TCP_ACK, iss + 1, irs + 1));
}

static void begin(const char *name) {
    testing = name;
    for (int i = 0; i < TCP_MAX; i++) kfree(table[i].r);
    CHECK(given == 0);                            /* 表裡沒有的環，都要還回去了 */
    memset(table, 0, sizeof table);
    memset(listening, 0, sizeof listening);
    his_window = 8192;
    his_options_len = 0;
    nsent = seen = netd_timed = unreachable = interrupt_at = 0;
    each_tick = 0;
    irs = 7000;
    pipes = 0;
    local++;
}

static struct tcp *open_to(void) {     /* 連上 HIM:80 */
    struct tcp *c = 0;
    each_tick = accept_it;
    CHECK(tcp_connect(HIM, 80, local, &c) == 0);
    each_tick = 0;
    CHECK(c && c->state == ESTABLISHED && quiet());
    return c;
}

static int used(void) {
    int n = 0;
    for (int i = 0; i < TCP_MAX; i++) n += table[i].state != CLOSED || table[i].held;
    return n;
}

/* ------------------------------------------------------------------ 測試 */
static void test_we_close_first(void) {
    begin("我們先關：四個封包，最後留在 TIME_WAIT 60 秒");
    struct tcp *c = open_to();
    tcp_close(c);
    CHECK(c->state == FIN_WAIT_1 && next_is(TCP_FIN | TCP_ACK, iss + 1, irs + 1));
    give(TCP_ACK, irs + 1, iss + 2);
    CHECK(c->state == FIN_WAIT_2 && quiet());
    give(TCP_FIN | TCP_ACK, irs + 1, iss + 2);
    CHECK(c->state == TIME_WAIT && next_is(TCP_ACK, iss + 2, irs + 2));

    pass(30 * PIT_HZ);
    give(TCP_FIN | TCP_ACK, irs + 1, iss + 2);    /* 最後那個 ACK 掉了：對方再送一次 FIN */
    CHECK(next_is(TCP_ACK, iss + 2, irs + 2));
    give(TCP_RST, irs + 2, 0);                    /* 有人想提早打斷它 */
    CHECK(c->state == TIME_WAIT && quiet());
    pass(59 * PIT_HZ);
    CHECK(used() == 1);                           /* 從最後一次 FIN 重新算 60 秒 */
    pass(2 * PIT_HZ);
    CHECK(used() == 0 && quiet());
}

static void test_they_close_first(void) {
    begin("對方先關：讀到檔尾，我們關了就沒有了");
    struct tcp *c = open_to();
    give(TCP_FIN | TCP_ACK, irs + 1, iss + 1);
    CHECK(c->state == CLOSE_WAIT && next_is(TCP_ACK, iss + 1, irs + 2));
    CHECK(tcp_read(c, 0, 1, 0) == 0);
    give(TCP_FIN | TCP_ACK, irs + 1, iss + 1);    /* 我們的 ACK 掉了：他再送一次，再回一次，不能又加一 */
    CHECK(c->state == CLOSE_WAIT && next_is(TCP_ACK, iss + 1, irs + 2));
    pass(1000 * PIT_HZ);
    CHECK(used() == 1);                           /* 程式還沒關：等多久都在 */
    tcp_close(c);
    CHECK(c->state == LAST_ACK && next_is(TCP_FIN | TCP_ACK, iss + 1, irs + 2));
    give(TCP_ACK, irs + 2, iss + 2);
    CHECK(used() == 0 && quiet());
}

static void test_both_close(void) {
    begin("兩邊同時關");
    struct tcp *c = open_to();
    tcp_close(c);
    CHECK(next_is(TCP_FIN | TCP_ACK, iss + 1, irs + 1));
    give(TCP_FIN | TCP_ACK, irs + 1, iss + 1);    /* 他還沒看到我們的 FIN */
    CHECK(c->state == CLOSING && next_is(TCP_ACK, iss + 2, irs + 2));
    give(TCP_ACK, irs + 2, iss + 2);
    CHECK(c->state == TIME_WAIT && quiet());

    begin("FIN 與對我們 FIN 的確認在同一個封包裡");
    c = open_to();
    tcp_close(c);
    CHECK(next_is(TCP_FIN | TCP_ACK, iss + 1, irs + 1));
    give(TCP_FIN | TCP_ACK, irs + 1, iss + 2);
    CHECK(c->state == TIME_WAIT && next_is(TCP_ACK, iss + 2, irs + 2));
}

static void refuse_it(void) {
    if (seen == nsent) return;
    iss = ntohl(sent[seen++].h.seq);
    give(TCP_RST, 0, 0);                          /* 沒有確認我們的 SYN：不算 */
    give(TCP_RST | TCP_ACK, 0, iss);              /* 確認的不是 SYN 之後那一號：不算，而且 RST 不能回 */
    CHECK(quiet() && table[0].state == SYN_SENT);
    give(TCP_RST | TCP_ACK, 0, iss + 1);
}
static void old_answer(void) {
    if (seen == nsent) return;
    iss = ntohl(sent[seen++].h.seq);
    give(TCP_SYN | TCP_ACK, 99, iss - 500);       /* 上一條連線遲到的回答：說「沒有這條」，繼續等 */
    CHECK(next_is(TCP_RST, iss - 500, 0) && table[0].state == SYN_SENT);
    from(HIM, 81, TCP_SYN | TCP_ACK, 5, iss + 1, 0);      /* 號碼都對，port 不對 */
    from(OTHER, 80, TCP_SYN | TCP_ACK, 5, iss + 1, 0);    /* port 都對，不是這台機器 */
    CHECK(next_is(TCP_RST, iss + 1, 0) && next_is(TCP_RST, iss + 1, 0) && table[0].state == SYN_SENT);
    give(TCP_ACK, 5, iss + 1);                    /* 對的確認，可是沒有 SYN */
    CHECK(quiet() && table[0].state == SYN_SENT);
    give(TCP_SYN | TCP_ACK, irs, iss + 1);
    CHECK(next_is(TCP_ACK, iss + 1, irs + 1));
}
static void test_connect(void) {
    struct tcp *c = 0;
    begin("被拒絕");
    each_tick = refuse_it;
    CHECK(tcp_connect(HIM, 80, local, &c) == -ECONNREFUSED && c == 0 && used() == 0);

    begin("不對的回答不能當成連上了");
    each_tick = old_answer;
    CHECK(tcp_connect(HIM, 80, local, &c) == 0 && c->rcv_nxt == irs + 1);

    begin("沒有人理：等一陣子放棄");
    uint32_t t = now;
    CHECK(tcp_connect(HIM, 80, local, &c) == -ETIMEDOUT && c == 0 && used() == 0);
    CHECK(now - t >= 5 * PIT_HZ && now - t <= 60 * PIT_HZ);

    begin("問不到 MAC");
    unreachable = 1;
    CHECK(tcp_connect(HIM, 80, local, &c) == -EHOSTUNREACH && used() == 0);

    begin("等的時候按 Ctrl+C，之後才到的回答要說沒有");
    interrupt_at = (int)now + 5;
    CHECK(tcp_connect(HIM, 80, local, &c) == -EINTR && used() == 0);
    iss = ntohl(sent[seen++].h.seq);
    give(TCP_SYN | TCP_ACK, irs, iss + 1);
    CHECK(next_is(TCP_RST, iss + 1, 0));
}

static void hello_goodbye(void) {      /* 還沒醒來，對方已經切掉了 */
    accept_it();
    give(TCP_RST, irs + 1, 0);
}
static void test_gone_already(void) {
    begin("連上了，可是還沒醒來就斷了：connect 成功，read 才說");
    struct tcp *c = 0;
    each_tick = hello_goodbye;
    CHECK(tcp_connect(HIM, 80, local, &c) == 0 && c && tcp_read(c, 0, 1, 0) == -ECONNRESET);
}

static void test_read_early(void) {
    begin("別的行程在還沒連上的時候就 read：要等，不能說結束了");
    struct tcp *c = &table[0];
    *c = (struct tcp){ .state = SYN_SENT, .held = 1, .peer = HIM, .peer_port = 80, .local = local };
    CHECK(tcp_read(c, 0, 10, 20) == -ETIMEDOUT);
    c->state = SYN_RCVD;
    CHECK(tcp_read(c, 0, 10, 20) == -ETIMEDOUT);
}

static void half_way(void) {           /* 交錯到一半，按了 Ctrl+C */
    if (seen == nsent) return;
    iss = ntohl(sent[seen++].h.seq);
    give(TCP_SYN, irs, 0);
    seen = nsent;
    interrupt_at = (int)now;
}
static void test_same_numbers(void) {
    begin("同樣四個號碼的舊連線還沒結束：不能再開一條");
    struct tcp *c = open_to();
    tcp_close(c);
    CHECK(tcp_connect(HIM, 80, local, &c) == -EBUSY && used() == 1);

    begin("交錯到一半就不要了：切斷");
    c = 0;
    each_tick = half_way;
    CHECK(tcp_connect(HIM, 80, local, &c) == -EINTR && c == 0 && used() == 0 && next_is(TCP_RST | TCP_ACK, iss + 1, irs + 1));
}

static void cross(void) {              /* 對方也正好來連我們：兩個 SYN 在路上交錯 */
    if (seen == nsent) return;
    iss = ntohl(sent[seen++].h.seq);
    give(TCP_SYN, irs, 0);
    CHECK(table[0].state == SYN_RCVD && next_is(TCP_SYN | TCP_ACK, iss, irs + 1));
    give(TCP_SYN | TCP_ACK, irs, iss + 1);        /* 他的 SYN＋ACK：SYN 收過了，只回一個 ACK */
    CHECK(next_is(TCP_ACK, iss + 1, irs + 1));
    give(TCP_ACK, irs + 1, iss + 1);
}
static void test_cross(void) {
    begin("兩邊的 SYN 交錯");
    struct tcp *c = 0;
    each_tick = cross;
    CHECK(tcp_connect(HIM, 80, local, &c) == 0 && c->state == ESTABLISHED && quiet());
}

static void test_reset(void) {
    begin("RST：序號剛好才算");
    struct tcp *c = open_to();
    give(TCP_RST, irs + 500, 0);                  /* 在視窗裡、可是不是剛好：問一聲，真的是他就會再送對的來 */
    CHECK(c->state == ESTABLISHED && next_is(TCP_ACK, iss + 1, irs + 1));
    give(TCP_RST, irs + 9000, 0);                 /* 視窗外面的：不理 */
    give(TCP_RST, irs - 5, 0);
    CHECK(c->state == ESTABLISHED && quiet());
    give(TCP_RST, irs + 1, 0);
    CHECK(tcp_read(c, 0, 1, 0) == -ECONNRESET && used() == 1);
    uint16_t mine = local;
    local++;
    CHECK(open_to() != c);                        /* 斷了，可是 fd 還在：那一格不能給別人 */
    tcp_close(table[1].held ? &table[1] : c);
    give(TCP_RST, irs + 1, 0);
    seen = nsent;
    local = mine;
    tcp_close(c);
    CHECK(used() == 0 && quiet());                /* 已經斷了：不送 FIN */

    begin("連上之後的怪封包：回一個 ACK 就好");
    c = open_to();
    give(TCP_SYN, irs + 1, 0);                    /* 對方重開機，用同樣的號碼再來 */
    CHECK(c->state == ESTABLISHED && next_is(TCP_ACK, iss + 1, irs + 1));
    give(TCP_ACK, irs + 1, iss + 5);              /* 確認了還沒送的 */
    CHECK(c->state == ESTABLISHED && next_is(TCP_ACK, iss + 1, irs + 1));
    give(TCP_FIN | TCP_ACK, irs + 9, iss + 1);    /* FIN 比前面的 8 bytes 早到：不能先收 */
    CHECK(c->state == ESTABLISHED && next_is(TCP_ACK, iss + 1, irs + 1));
    give(TCP_FIN, irs + 1, 0);                    /* 沒有 ACK：不看 */
    CHECK(c->state == ESTABLISHED && quiet());
}

static void test_wrap(void) {
    begin("序號繞回 0");
    irs = 0xFFFFFFFF;                             /* 對方的 SYN 是最後一號，下一號就是 0 */
    struct tcp *c = open_to();
    c->snd_una = c->snd_nxt = c->snd_max = c->snd_end = iss = 0xFFFFFFFF;   /* 我們的 FIN 也是 */
    tcp_close(c);
    CHECK(next_is(TCP_FIN | TCP_ACK, iss, 0));
    give(TCP_ACK, 0, 0xFFFFFFFF);                 /* 舊的確認：0xFFFFFFFF 在 0 的前面，不是還沒送的 */
    CHECK(c->state == FIN_WAIT_1 && quiet());
    give(TCP_ACK, 0, 0);
    CHECK(c->state == FIN_WAIT_2);
    give(TCP_FIN | TCP_ACK, 0, 0);
    CHECK(c->state == TIME_WAIT && next_is(TCP_ACK, 0, 1));
}

static void test_give_up(void) {
    begin("關了之後對方不見了：不能永遠佔著一格");
    for (int stage = 0; stage < 3; stage++) {
        struct tcp *c = open_to();
        if (stage == 1) give(TCP_FIN | TCP_ACK, irs + 1, iss + 1);
        tcp_close(c);
        if (stage == 2) give(TCP_ACK, irs + 1, iss + 2);      /* 確認了我們的 FIN，自己卻一直不關 */
        pass((stage == 2 ? 59 : 62) * PIT_HZ);
        CHECK(used() == 1);
        pass(2 * PIT_HZ);
        CHECK(used() == 0);
        seen = nsent;
        local++;
    }
}

static void test_full(void) {
    begin("表滿了：丟最老的 TIME_WAIT；都還在用的就不行");
    struct tcp *all[TCP_MAX], *c = 0;
    for (int i = 0; i < TCP_MAX; i++, local++) all[i] = open_to();
    CHECK(tcp_connect(HIM, 80, local, &c) == -ENOBUFS && quiet());
    for (int i = 0; i < 3; i++) {                 /* 第 5、2、9 條依序關掉 */
        struct tcp *d = all[i == 0 ? 5 : i == 1 ? 2 : 9];
        pass(100);
        local = d->local;
        uint32_t una = d->snd_una;
        tcp_close(d);
        give(TCP_FIN | TCP_ACK, irs + 1, una + 2 - 1);
        CHECK(d->state == TIME_WAIT);
    }
    seen = nsent;
    local = 60000;
    c = open_to();
    CHECK(c == all[5] && all[2]->state == TIME_WAIT && all[9]->state == TIME_WAIT);
    CHECK(tcp_port_used(local) && !tcp_port_used(1));
}

static void test_names(void) {
    begin("netstat");
    struct connent e;
    open_to();
    CHECK(tcp_list(LISTEN_MAX, &e) == 1 && e.local == local && e.peer == HIM && e.peer_port == 80 && !strcmp(e.state, "ESTABLISHED"));
    CHECK(tcp_list(1, &e) == 0 && tcp_list(TCP_MAX, &e) == 0);
}

static void test_first_seq(void) {
    begin("起始序號：跟著時鐘走，每一條都不一樣");
    uint32_t a[3];
    for (int i = 0; i < 3; i++, local++) {
        open_to();
        a[i] = iss;
        if (i) pass(100);
    }
    CHECK(a[0] != a[1] && a[1] != a[2] && a[0] - a[1] != a[1] - a[2] && a[0]);
    for (int i = 0; i < 50; i++) {                /* 同樣四個號碼再連一次：一定要在上一次的後面 */
        uint32_t was = iss;
        pass(5);
        for (int k = 0; k < TCP_MAX; k++) kfree(table[k].r);
        memset(table, 0, sizeof table);
        open_to();
        CHECK(i == 0 || (int32_t)(iss - was) > 0);
    }
}

/* ------------------------------------------------------------------ 資料（Step 45）*/

static int right(uint32_t at, uint32_t from, uint32_t len) {   /* user[at..] 是不是對方那一串的第 from 個起 */
    for (uint32_t i = 0; i < len; i++) {
        if (user[at + i] != pat(from + i)) return 0;
    }
    return 1;
}
static uint32_t told(void) { return ntohs(sent[nsent - 1].h.window); }

static struct tcp *asleep;
static int reused;
static void fail_and_reuse(void) {     /* 有人在 read 裡睡著的時候，connect 失敗了，又有別人要連線 */
    each_tick = 0;
    asleep->state = CLOSED;
    asleep->error = -ECONNREFUSED;
    tcp_close(asleep);
    reused = claim() == asleep;
    wake_all(&asleep->changed);
}
static void other_reader(void) { tcp_read(&table[0], 1000, 6, 0); }      /* 同一個 fd，fork 出來的另一個行程 */

static void test_read(void) {
    begin("讀：不管封包怎麼分");
    struct tcp *c = open_to();
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1, 3);
    CHECK(next_is(TCP_ACK, iss + 1, irs + 4));
    from(HIM, 80, TCP_ACK | TCP_PSH, irs + 4, iss + 1, 5);
    CHECK(next_is(TCP_ACK, iss + 1, irs + 9));
    CHECK(tcp_read(c, 0, 2, 0) == 2 && tcp_read(c, 2, 100, 0) == 6 && right(0, 0, 8));
    CHECK(tcp_read(c, 0, 100, 10) == -ETIMEDOUT && tcp_read(c, 0, 0, 0) == 0);

    from(HIM, 80, TCP_ACK, irs + 9, iss + 1, 10);
    from(HIM, 80, TCP_ACK, irs + 14, iss + 1, 12);    /* 前 5 個收過了，後 7 個是新的 */
    from(HIM, 80, TCP_ACK, irs + 9, iss + 1, 10);     /* 整段都收過了 */
    CHECK(next_is(TCP_ACK, iss + 1, irs + 19) && next_is(TCP_ACK, iss + 1, irs + 26) && next_is(TCP_ACK, iss + 1, irs + 26));
    from(HIM, 80, TCP_ACK, irs + 9000, iss + 1, 10);  /* 超過視窗 */
    CHECK(next_is(TCP_ACK, iss + 1, irs + 26));
    CHECK(tcp_read(c, 0, 100, 0) == 17 && right(0, 8, 17));
    CHECK(tcp_read(c, BAD, 5, 0) == -EFAULT);

    from(HIM, 80, TCP_FIN | TCP_ACK, irs + 26, iss + 1, 4);      /* 資料與 FIN 在同一個封包 */
    CHECK(c->state == CLOSE_WAIT && next_is(TCP_ACK, iss + 1, irs + 31));
    CHECK(tcp_read(c, 0, 100, 0) == 4 && right(0, 25, 4) && tcp_read(c, 0, 100, 0) == 0 && tcp_read(c, 0, 100, 0) == 0);
    tcp_close(c);
    give(TCP_ACK, irs + 31, iss + 2);
    CHECK(used() == 0);

    begin("讀：準備頁的時候，別的行程先讀走了");
    c = open_to();
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1, 10);
    paging = other_reader;
    CHECK(tcp_read(c, 0, 100, 0) == 4 && right(0, 6, 4) && right(1000, 0, 6));
    from(HIM, 80, TCP_ACK, irs + 11, iss + 1, 6);
    paging = other_reader;
    CHECK(tcp_read(c, 0, 100, 5) == -ETIMEDOUT);

    begin("讀：睡著的時候，這一條沒連上，格子不能馬上給別人");
    c = asleep = open_to();
    each_tick = fail_and_reuse;
    CHECK(tcp_read(c, 0, 1, 0) == -ECONNREFUSED && !reused && claim() == c);

    begin("跳號而且不佔序號的，不回：自己連自己的時候，兩邊會一直回下去");
    c = open_to();
    give(TCP_ACK, irs + 5, iss + 1);
    CHECK(quiet());
    give(TCP_ACK, irs, iss + 1);                      /* 問「你還在嗎」的封包就是這樣，要回 */
    CHECK(next_is(TCP_ACK, iss + 1, irs + 1));
}

static void test_our_window(void) {
    begin("我們的視窗：放得下多少說多少，滿了就是 0");
    struct tcp *c = open_to();
    CHECK(told() == 8192);
    for (int i = 0; i < 5; i++) from(HIM, 80, TCP_ACK, irs + 1 + 1460 * (uint32_t)i, iss + 1, 1460);
    CHECK(told() == 8192 - 7300);
    from(HIM, 80, TCP_FIN | TCP_ACK, irs + 7301, iss + 1, 1460);     /* 只放得下 892：剩下的與 FIN 都不算收到 */
    CHECK(c->state == ESTABLISHED && told() == 0 && ntohl(sent[nsent - 1].h.ack) == irs + 8193);
    from(HIM, 80, TCP_ACK, irs + 8193, iss + 1, 1);                  /* 視窗是 0 還送來 */
    CHECK(told() == 0 && ntohl(sent[nsent - 1].h.ack) == irs + 8193);
    seen = nsent;
    CHECK(tcp_read(c, 0, 1000, 0) == 1000 && quiet());               /* 只空出一點點：不說 */
    from(HIM, 80, TCP_ACK, irs + 8193, iss + 1, 1);
    CHECK(told() == 0);                                              /* 他來問也一樣：說 1000 的話，他就送 1000 */
    seen = nsent;
    CHECK(tcp_read(c, 1000, 3100, 0) == 3100 && seen + 1 == nsent && told() == 4100);   /* 空出一半以上：主動說 */
    seen = nsent;
    CHECK(tcp_read(c, 4100, 9000, 0) == 4092 && right(0, 0, 8192) && quiet());      /* 又空出 4092，還差 4 個才到一半：他知道的夠用，不說 */
    from(HIM, 80, TCP_FIN | TCP_ACK, irs + 8193, iss + 1, 568);      /* 繞過環的結尾 */
    CHECK(tcp_read(c, 0, 9000, 0) == 568 && right(0, 8192, 568) && tcp_read(c, 0, 1, 0) == 0);
}

/* 看過的最後一個之後，送出去的資料是不是 user[] 接下去的那些；回傳總共到第幾個，每段最長多少記在 longest */
static uint32_t longest;
static uint32_t flows(uint32_t at) {
    for (longest = 0; seen < nsent; seen++) {
        uint32_t seq = ntohl(sent[seen].h.seq) - iss - 1;
        CHECK(seq == at || sent[seen].len == 0);
        uint32_t wrong = 0;
        for (uint32_t i = 0; i < sent[seen].len; i++) wrong += sent[seen].data[i] != pat(at + i);
        CHECK(wrong == 0);
        at += sent[seen].len;
        if (sent[seen].len > longest) longest = sent[seen].len;
    }
    return at;
}

static uint32_t acked;                 /* 對方確認到第幾個 */
static void slowly(void) {             /* 每個 tick 確認 1000 個；視窗說多少就不能超過 */
    uint32_t sent_to = table[0].snd_nxt - iss - 1;
    CHECK(sent_to - acked <= his_window);
    if (sent_to == acked) return;
    acked += sent_to - acked < 1000 ? sent_to - acked : 1000;
    give(TCP_ACK, irs + 1, iss + 1 + acked);
}

static void test_write(void) {
    begin("寫：對方放得下多少才送多少，滿了就睡");
    for (uint32_t i = 0; i < sizeof user; i++) user[i] = pat(i);
    his_window = 3000;
    memcpy(his_options, (uint8_t[]){ 1, 1, 2, 4, 4, 0, 0, 0 }, 8);   /* 墊兩格，MSS 1024 */
    his_options_len = 8;
    struct tcp *c = open_to();
    CHECK(c->mss == 1024);
    CHECK(tcp_write(c, 0, 5000, 0) == 5000);         /* 抄進環就返回 */
    CHECK(flows(0) == 2048 && longest == 1024);   /* 第三段只放得下 952：等路上的到了再說 */
    acked = 0;
    each_tick = slowly;
    CHECK(tcp_write(c, 5000, 20000, 0) == 20000);    /* 環只有 8 KB：中間一定要睡 */
    for (int i = 0; i < 60; i++) slowly();
    each_tick = 0;
    CHECK(flows(2048) == 25000 && longest == 1024 && acked == 25000 && c->snd_una == c->snd_end);
    CHECK(tcp_write(c, BAD, 5, 0) == -EFAULT && tcp_write(c, 0, 0, 0) == 0);

    his_window = 0;                               /* 關上；之後再打開 */
    give(TCP_ACK, irs + 1, iss + 1 + 25000);
    CHECK(tcp_write(c, 25000, 700, 0) == 700 && quiet());
    his_window = 300;
    give(TCP_ACK, irs + 1, iss + 1 + 25000);
    CHECK(flows(25000) == 25300);                 /* 路上沒有東西：再小也送，不然永遠不動 */
    his_window = 3000;
    give(TCP_ACK, irs + 1, iss + 1 + 25300);
    CHECK(flows(25300) == 25700);

    interrupt_at = (int)now + 3;
    CHECK(tcp_write(c, 25700, 9000, 0) == 8192 - 400);   /* 環裡還有 400 個沒人確認。 塞滿了還沒寫完，按了 Ctrl+C：寫進去的算數 */
    interrupt_at = (int)now + 3;
    CHECK(tcp_write(c, 0, 1, 0) == -EINTR);
}

static void test_old_window(void) {
    begin("晚到的封包說的視窗不算");
    struct tcp *c = open_to();
    CHECK(tcp_write(c, 0, 500, 0) == 500);
    his_window = 100;
    from(HIM, 80, TCP_ACK, irs + 1, iss + 501, 5);
    his_window = 5000;
    from(HIM, 80, TCP_ACK, irs + 1, iss + 301, 2);    /* 資料比較早 */
    CHECK(c->snd_wnd == 100);
    give(TCP_ACK, irs + 6, iss + 301);                /* 確認比較早 */
    CHECK(c->snd_wnd == 100 && c->snd_una == iss + 501);
    his_window = 200;
    give(TCP_ACK, irs + 6, iss + 501);
    CHECK(c->snd_wnd == 200);

    begin("寫的時候繞過環的結尾：還是一個封包");
    c = open_to();
    c->snd_una = c->snd_nxt = c->snd_max = c->snd_end = 0xFFFFFFFF - 99;       /* 序號也剛好繞回 0 */
    iss = c->snd_una - 1;
    seen = nsent;
    CHECK(tcp_write(c, 0, 500, 0) == 500 && flows(0) == 500 && longest == 500);
}

static void test_last_words(void) {
    begin("關了之後，寫進去的還是要送完，FIN 在最後");
    his_window = 1000;
    struct tcp *c = open_to();
    CHECK(tcp_write(c, 0, 2500, 0) == 2500);
    tcp_close(c);
    CHECK(c->state == FIN_WAIT_1 && flows(0) == 536);
    acked = 0;
    for (int i = 0; i < 3; i++) slowly();
    CHECK(flows(536) == 2500 && sent[nsent - 1].h.flags == (TCP_FIN | TCP_ACK | TCP_PSH) && c->state == FIN_WAIT_1);
    give(TCP_ACK, irs + 1, iss + 1 + 2501);
    CHECK(c->state == FIN_WAIT_2);

    begin("對方說完了，我們還可以說");
    c = open_to();
    give(TCP_FIN | TCP_ACK, irs + 1, iss + 1);
    CHECK(tcp_read(c, 0, 1, 0) == 0 && tcp_write(c, 0, 400, 0) == 400 && flows(0) == 400);
}

static void test_broken(void) {
    begin("被切斷：先讀完收到的，再說斷了；寫的話 EPIPE 與 SIGPIPE");
    struct tcp *c = open_to();
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1, 6);
    give(TCP_RST, irs + 7, 0);
    CHECK(tcp_read(c, 0, 100, 0) == 6 && right(0, 0, 6) && tcp_read(c, 0, 100, 0) == -ECONNRESET);
    CHECK(tcp_write(c, 0, 10, 0) == -EPIPE && pipes == 1);
    seen = nsent;
    tcp_close(c);
    CHECK(used() == 0 && quiet());

    begin("還沒讀完就關：切斷，不是好好說再見");
    c = open_to();
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1, 6);
    seen = nsent;
    tcp_close(c);
    CHECK(next_is(TCP_RST | TCP_ACK, iss + 1, irs + 7) && used() == 0);

    begin("關了之後他還送資料來：切斷");
    c = open_to();
    tcp_close(c);
    give(TCP_ACK, irs + 1, iss + 2);
    seen = nsent;
    from(HIM, 80, TCP_ACK, irs + 1, iss + 2, 6);
    CHECK(next_is(TCP_RST | TCP_ACK, iss + 2, irs + 1) && used() == 0);
}

static void test_options(void) {
    static const struct { uint8_t o[8], len; uint32_t mss; } t[] = {
        { { 0 }, 0, 536 }, { { 2, 4, 5, 180 }, 4, 1460 }, { { 2, 4, 35, 40 }, 4, 1460 }, { { 2, 4, 0, 1 }, 4, 64 },
        { { 3, 3, 7, 1, 2, 4, 2, 0 }, 8, 512 },                             /* 前面有不認得的：照長度跳過 */
        { { 3, 0, 2, 4, 2, 0, 1, 1 }, 8, 536 }, { { 3, 1, 2, 4, 2, 0, 1, 1 }, 8, 536 },   /* 長度 0、1：不能原地打轉 */
        { { 1, 1, 1, 2 }, 4, 536 }, { { 3, 9, 1, 1 }, 4, 536 }, { { 0, 2, 4, 2 }, 4, 536 }, /* 切在中間、超過結尾、0 之後 */
    };
    for (uint32_t i = 0; i < sizeof t / sizeof *t; i++) {
        begin("SYN 的選項");
        memcpy(his_options, t[i].o, 8);
        his_options_len = t[i].len;
        struct tcp *c = open_to();
        CHECK(c->mss == t[i].mss);
    }
}

/* 過 ticks 個 tick，這中間應該剛好送出 n 段，而且就在最後一個 tick */
static int just_then(uint32_t ticks, int n) {
    int before = nsent;
    pass(ticks - 1);
    if (nsent != before) return printf("     （早了：送出了 %d 段）\n", nsent - before), 0;
    tick();
    if (nsent != before + n) return printf("     （送出了 %d 段）\n", nsent - before), 0;
    return 1;
}

static int late_by = 2;
static void late_answer(void) {        /* 第 late_by 個 SYN 才回 */
    if (nsent < late_by) return;
    iss = ntohl(sent[0].h.seq);
    give(TCP_SYN | TCP_ACK, irs, iss + 1);
    seen = nsent;
}

static void test_resend(void) {
    begin("沒有回音：1、2、4、8、16 秒重送，63 秒放棄");
    struct tcp *c = open_to();
    CHECK(tcp_write(c, 0, 100, 0) == 100 && flows(0) == 100);
    for (uint32_t wait = PIT_HZ; wait <= 16 * PIT_HZ; wait *= 2) {
        CHECK(just_then(wait, 1) && flows(0) == 100);
    }
    CHECK(just_then(32 * PIT_HZ, 1) && next_is(TCP_RST | TCP_ACK, iss + 101, irs + 1));
    CHECK(tcp_read(c, 0, 1, 0) == -ETIMEDOUT && tcp_write(c, 0, 1, 0) == -ETIMEDOUT);

    begin("塞滿了在等的 write，放棄的時候也要醒");
    c = open_to();
    CHECK(tcp_write(c, 0, 20000, 0) == 8192 && tcp_write(c, 0, 1, 0) == -ETIMEDOUT);

    begin("SYN 沒有回音：再送 3 次，15 秒放棄");
    c = 0;
    uint32_t start = now;
    CHECK(tcp_connect(HIM, 80, local, &c) == -ETIMEDOUT && now - start == 15 * PIT_HZ && nsent == 4 && used() == 0);
    for (int i = 0; i < 4; i++) CHECK(sent[i].h.flags == TCP_SYN && sent[i].h.seq == sent[0].h.seq);

    begin("有回音就從頭計時，不是從送出去的時候");
    c = open_to();
    CHECK(tcp_write(c, 0, 200, 0) == 200);
    pass(PIT_HZ - 10);
    CHECK(tcp_write(c, 200, 200, 0) == 200);
    give(TCP_ACK, irs + 1, iss + 201);
    flows(0);
    CHECK(just_then(c->rto, 1) && flows(200) == 400);
    give(TCP_ACK, irs + 1, iss + 401);
    pass(100 * PIT_HZ);
    CHECK(quiet());                               /* 都到了：不再計時 */

    begin("又送了新的，也不能把時間往後推");
    c = open_to();
    CHECK(tcp_write(c, 0, 10, 0) == 10);
    pass(PIT_HZ / 2);
    CHECK(tcp_write(c, 10, 10, 0) == 10 && flows(0) == 20);
    CHECK(just_then(PIT_HZ / 2, 1) && flows(0) == 20);

    begin("SYN 掉過：從一個封包開始，等 3 秒");
    c = 0;
    each_tick = late_answer;
    CHECK(tcp_connect(HIM, 80, local, &c) == 0 && c->cwnd == c->mss && c->rto == 3 * PIT_HZ);
    each_tick = 0;

    begin("SYN 掉了三次：連上之後也是等 3 秒");
    c = 0;
    late_by = 4;
    each_tick = late_answer;
    CHECK(tcp_connect(HIM, 80, local, &c) == 0 && c->rto == 3 * PIT_HZ);
    each_tick = 0;
    late_by = 2;

    begin("FIN 沒有回音也重送");
    c = open_to();
    tcp_close(c);
    CHECK(next_is(TCP_FIN | TCP_ACK, iss + 1, irs + 1));
    CHECK(just_then(PIT_HZ, 1) && next_is(TCP_FIN | TCP_ACK, iss + 1, irs + 1) && c->state == FIN_WAIT_1);
}

static uint32_t trip;
static void round_trip(struct tcp *c, uint32_t at) {       /* 送一段，過 trip 個 tick 才有回音 */
    CHECK(tcp_write(c, at, 10, 0) == 10);
    pass(trip);
    give(TCP_ACK, irs + 1, iss + 1 + at + 10);
    seen = nsent;
}

static void test_measure(void) {
    begin("等多久：量出來的");
    struct tcp *c = open_to();
    CHECK(c->rto == RTO_MIN);
    c->srtt = 0;                                  /* 當作握手沒有量到 */
    c->rto = 5 * PIT_HZ;
    trip = 2 * PIT_HZ - 1;
    round_trip(c, 0);
    CHECK(c->rto == 2 * PIT_HZ + 4 * PIT_HZ);     /* 第一次：平均 2 秒，變動 1 秒 */
    for (uint32_t i = 1; i < 40; i++) round_trip(c, i * 10);
    CHECK(c->rto >= 2 * PIT_HZ && c->rto < 2 * PIT_HZ + 20);       /* 一直都是 2 秒：就等 2 秒多一點 */
    trip = 3 * PIT_HZ / 2;
    for (uint32_t i = 40; i < 44; i++) round_trip(c, i * 10);
    CHECK(c->rto > 2 * PIT_HZ + 20);              /* 忽快忽慢：等久一點 */
    uint32_t rto = c->rto;

    CHECK(tcp_write(c, 440, 10, 0) == 10);           /* 重送過的不能量：分不出是回答哪一次 */
    pass(rto + 1);
    give(TCP_ACK, irs + 1, iss + 451);
    CHECK(c->rto == 2 * rto && !c->timing);       /* 加倍之後，量到新的才改回來 */
    seen = nsent;
    trip = 10;
    round_trip(c, 450);
    CHECK(c->rto < 2 * rto);
}

static void test_later(void) {
    begin("後面的先到：先放著，前面的到了一起算");
    struct tcp *c = open_to();
    from(HIM, 80, TCP_FIN | TCP_ACK, irs + 41, iss + 1, 10);       /* 最後一段和 FIN 最先到 */
    from(HIM, 80, TCP_ACK, irs + 11, iss + 1, 10);
    from(HIM, 80, TCP_ACK, irs + 26, iss + 1, 20);                 /* 和下一段重疊 */
    from(HIM, 80, TCP_ACK, irs + 16, iss + 1, 20);
    for (int i = 0; i < 4; i++) CHECK(next_is(TCP_ACK, iss + 1, irs + 1));
    CHECK(c->state == ESTABLISHED && tcp_read(c, 0, 1, 1) == -ETIMEDOUT);
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1, 12);
    CHECK(next_is(TCP_ACK, iss + 1, irs + 52) && c->state == CLOSE_WAIT);
    CHECK(tcp_read(c, 0, 100, 0) == 50 && right(0, 0, 50) && tcp_read(c, 0, 1, 0) == 0);

    begin("只掉一個，後面來了很多個：接在一起的算一段");
    c = open_to();
    for (uint32_t i = 1; i < 12; i++) from(HIM, 80, TCP_ACK, irs + 1 + i * 10, iss + 1, 10);
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1, 10);
    CHECK(tcp_read(c, 0, 1000, 0) == 120 && right(0, 0, 120));

    begin("先到的那一段，整個蓋在後來的裡面");
    c = open_to();
    from(HIM, 80, TCP_ACK, irs + 11, iss + 1, 5);
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1, 30);
    CHECK(c->rcv_nxt == irs + 31 && tcp_read(c, 0, 1000, 0) == 30 && right(0, 0, 30));

    begin("洞太多，記著的不能被後來的擠掉");
    c = open_to();
    for (uint32_t i = 1; i <= 6; i++) from(HIM, 80, TCP_ACK, irs + 1 + i * 20, iss + 1, 10);
    for (uint32_t i = 0; i < 4; i++) {
        from(HIM, 80, TCP_ACK, irs + 1 + (i ? i * 20 + 10 : 0), iss + 1, i ? 10 : 20);
        CHECK(c->rcv_nxt == irs + 1 + i * 20 + 30);
    }

    begin("跳號的來了，剛好也有資料要送：還是要單獨回一個");
    c = open_to();
    CHECK(tcp_write(c, 0, 3000, 0) == 3000 && flows(0) == 1608);
    from(HIM, 80, TCP_ACK, irs + 11, iss + 1 + 1608, 5);
    CHECK(sent[nsent - 1].len == 0 && ntohl(sent[nsent - 1].h.ack) == irs + 1 && flows(1608) == 3000);

    begin("洞太多：記不下的不收，對方會再送");
    c = open_to();
    for (uint32_t i = 1; i <= 6; i++) from(HIM, 80, TCP_ACK, irs + 1 + i * 20, iss + 1, 10);
    for (uint32_t i = 0; i <= 6; i++) from(HIM, 80, TCP_ACK, irs + 1 + i * 20, iss + 1, 20);
    CHECK(tcp_read(c, 0, 1000, 0) == 140 && right(0, 0, 140));

    begin("先到的也不能超過視窗");
    c = open_to();
    from(HIM, 80, TCP_ACK, irs + 1 + 8000, iss + 1, 1000);
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1, 1000);
    for (uint32_t i = 1; i < 8; i++) from(HIM, 80, TCP_ACK, irs + 1 + i * 1000, iss + 1, 1000);
    CHECK(ntohl(sent[nsent - 1].h.ack) == irs + 1 + 8192 && told() == 0);
    CHECK(tcp_read(c, 0, 9000, 0) == 8192 && right(0, 0, 8192));
}

static void test_three_dups(void) {
    begin("三個一樣的 ACK：不等逾時，只補那一段");
    struct tcp *c = open_to();
    his_window = 20000;
    give(TCP_ACK, irs + 1, iss + 1);
    c->mss = 1000;
    c->cwnd = 8000;
    CHECK(tcp_write(c, 0, 8000, 0) == 8000 && flows(0) == 8000);
    give(TCP_ACK, irs + 1, iss + 1);
    give(TCP_ACK, irs + 1, iss + 1);
    his_window = 19000;
    give(TCP_ACK, irs + 1, iss + 1);              /* 視窗不一樣：他是來說視窗的，不算 */
    CHECK(quiet());
    give(TCP_ACK, irs + 1, iss + 1);
    CHECK(seen + 1 == nsent && flows(0) == 1000 && c->cwnd == 4000);
    give(TCP_ACK, irs + 1, iss + 1);
    CHECK(quiet());                               /* 第四個：補過了 */
    give(TCP_ACK, irs + 1, iss + 1 + 3000);       /* 還有一個洞在 3000 */
    CHECK(seen + 1 == nsent && flows(3000) == 4000);
    give(TCP_ACK, irs + 1, iss + 1 + 8000);
    CHECK(quiet() && !c->mending && c->cwnd == 4000);
}

static void test_far(void) {
    begin("送了 2 GB 都沒有掉過，之後掉了一段");
    struct tcp *c = open_to();
    c->snd_una = c->snd_nxt = c->snd_max = c->snd_end = iss + 1;
    for (int i = 0; i < 5; i++) {                 /* 一次跳半個 GB：只有序號往前走，當作中間的都送過了 */
        iss += 0x20000000;
        c->snd_nxt = c->snd_max = c->snd_end = iss + 1;
        give(TCP_ACK, irs + 1, iss + 1);
    }
    c->cwnd = 8000;
    seen = nsent;
    CHECK(tcp_write(c, 0, 4000, 0) == 4000);
    flows(0);
    for (int i = 0; i < 3; i++) give(TCP_ACK, irs + 1, iss + 1);
    CHECK(seen + 1 == nsent && flows(0) == 536);
}

static void test_cwnd(void) {
    begin("路上放多少：從 3 個開始，逾時就回到 1 個");
    his_window = 60000;
    memcpy(his_options, (uint8_t[]){ 2, 4, 3, 232 }, 4);           /* MSS 1000 */
    his_options_len = 4;
    struct tcp *c = open_to();
    CHECK(tcp_write(c, 0, 8000, 0) == 8000 && flows(0) == 3000);
    give(TCP_ACK, irs + 1, iss + 1 + 1000);       /* 每個 ACK 多放一個：走一個，進兩個 */
    CHECK(flows(3000) == 5000);
    give(TCP_ACK, irs + 1, iss + 1 + 2000);
    CHECK(flows(5000) == 7000);
    CHECK(just_then(c->rto, 1) && flows(2000) == 3000 && c->ssthresh == 2500);
    CHECK(just_then(c->rto, 1) && flows(2000) == 3000 && c->ssthresh == 2500);   /* 又逾時：還是同一次塞車，不再砍一半 */
    give(TCP_ACK, irs + 1, iss + 1 + 3000);
    CHECK(flows(3000) == 5000);
    for (int i = 0; i < 4; i++) give(TCP_ACK, irs + 1, iss + 1 + 3000);
    CHECK(quiet());                               /* 這些是他重複收到的回音，不是又掉了 */
    give(TCP_ACK, irs + 1, iss + 1 + 6000);       /* 他有後面的：不要再送一次 */
    CHECK(c->cwnd == 3000 && flows(6000) == 8000);
    give(TCP_ACK, irs + 1, iss + 1 + 8000);
    CHECK(c->cwnd == 3333);                       /* 過了 ssthresh：一趟只加一個封包 */
}

static void test_probe(void) {
    begin("視窗是 0：隔一陣子送 1 個 byte 去問，問多久都可以");
    struct tcp *c = open_to();
    his_window = 0;
    give(TCP_ACK, irs + 1, iss + 1);
    CHECK(tcp_write(c, 0, 1500, 0) == 1500 && quiet());
    for (int i = 0; i < 20; i++) {
        int before = nsent;
        for (int k = 0; k < 61 * PIT_HZ && nsent == before; k++) tick();
        CHECK(nsent == before + 1 && flows(0) == 1);
        give(TCP_ACK, irs + 1, iss + 1);
    }
    his_window = 8000;                            /* 打開了。那個 byte 他沒收，從頭送 */
    give(TCP_ACK, irs + 1, iss + 1);
    CHECK(flows(0) == 1500);
    give(TCP_ACK, irs + 1, iss + 1 + 1500);

    begin("拿去問的那個 byte 他沒收：之後的 ACK 不能算它");
    c = open_to();
    his_window = 0;
    give(TCP_ACK, irs + 1, iss + 1);
    CHECK(tcp_write(c, 0, 10, 0) == 10 && just_then(c->rto, 1) && flows(0) == 1);
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1, 5);
    CHECK(next_is(TCP_ACK, iss + 1, irs + 6));

    begin("問了很久才打開：之後掉的那一段，從頭算時間與次數");
    c = open_to();
    his_window = 0;
    give(TCP_ACK, irs + 1, iss + 1);
    CHECK(tcp_write(c, 0, 1000, 0) == 1000);
    tcp_close(c);                                 /* 程式關了：只問 5 次 */
    for (int i = 0; i < 5; i++) {
        pass(c->rto);
        give(TCP_ACK, irs + 1, iss + 1);
    }
    his_window = 8000;
    give(TCP_ACK, irs + 1, iss + 1);
    seen = nsent;
    CHECK(c->rto == RTO_MIN && just_then(PIT_HZ, 1) && flows(0) == 536 && used() == 1);

    begin("問的那段時間，不是來回的時間");
    c = open_to();
    his_window = 0;
    give(TCP_ACK, irs + 1, iss + 1);
    CHECK(tcp_write(c, 0, 100, 0) == 100);
    pass(PIT_HZ * 3 / 2);
    his_window = 8000;
    give(TCP_ACK, irs + 1, iss + 1);
    give(TCP_ACK, irs + 1, iss + 101);
    CHECK(c->rto == RTO_MIN && c->srtt < 20);

    begin("程式不在了，就不會問一輩子");
    c = open_to();
    his_window = 0;
    give(TCP_ACK, irs + 1, iss + 1);
    CHECK(tcp_write(c, 0, 3000, 0) == 3000);
    tcp_close(c);
    for (int k = 0; k < 130 * PIT_HZ; k++) {
        int before = nsent;
        tick();
        if (nsent != before && used()) give(TCP_ACK, irs + 1, iss + 1);
    }
    CHECK(used() == 0);
}

/* ------------------------------------------------------------------ 自己連自己，中間的線亂來 */
#define ROAD 64
static struct { uint8_t *p; uint32_t len, due, order; } road[ROAD];
static uint32_t dice = 1, harm;        /* harm：百分之幾出事 */
static uint32_t sent_out, top, again, got;       /* 送到過第幾號；重送了幾段；讀到第幾個 */
static uint32_t roll(uint32_t n) { return (dice = dice * 1103515245 + 12345) >> 16 & 0x7FFF ? (dice >> 16 & 0x7FFF) % n : 0; }

static void lossy(const uint8_t *p, uint32_t len) {
    const struct tcp_hdr *h = (const struct tcp_hdr *)p;
    uint32_t n = len - (h->off >> 4) * 4u + !!(h->flags & TCP_FIN), seq = ntohl(h->seq);
    if (n) {
        if (top && (int32_t)(seq - top) < 0) again++;
        if (!top || (int32_t)(seq + n - top) > 0) top = seq + n;
    }
    uint32_t x = roll(100), copies = x < harm ? 0 : x < 2 * harm ? 2 : 1, slow = x >= 2 * harm && x < 3 * harm ? 1 + roll(5) : 0;
    for (int i = 0; i < ROAD && copies; i++) {
        if (road[i].p) continue;
        road[i].p = memcpy(malloc(len), p, len);
        road[i].len = len;
        road[i].due = now + 1 + slow;
        road[i].order = ++sent_out;
        copies--;
    }
}

static void arrive(void) {             /* 到了的交給 tcp.c；讀的人有時候讀、有時候不讀 */
    for (;;) {                         /* 該到的裡面，先送的先到 */
        int k = -1;
        for (int i = 0; i < ROAD; i++) {
            if (road[i].p && (int32_t)(now - road[i].due) >= 0 && (k < 0 || road[i].due < road[k].due || (road[i].due == road[k].due && road[i].order < road[k].order))) k = i;
        }
        if (k < 0) break;
        uint8_t *p = road[k].p;
        road[k].p = 0;
        tcp_input(NET_IP, p, road[k].len);
        free(p);
    }
    struct tcp *c = &table[0];
    if (c->held && c->state == ESTABLISHED && c->rcv_nxt != c->rcv_read && roll(4) == 0) {
        int n = tcp_read(c, 200000, 1 + roll(5000), 0);
        CHECK(n > 0 && right(200000, got, (uint32_t)n));
        got += (uint32_t)n;
    }
}

static void test_bad_road(void) {
    for (uint32_t i = 0; i < 200000; i++) user[i] = pat(i);
    int unlucky = 0, before = failed;
    for (uint32_t seed = 1; seed <= 400; seed++) {
        begin("線亂丟、重複、晚到：一個 byte 都不能錯");
        harm = seed % 4 * 5;
        dice = seed;
        secret = seed * 2 + 1;                    /* 起始序號也固定：同一個種子，每次都一樣 */
        now = seed * 100000;
        top = again = got = 0;
        struct tcp *c = 0;
        each_tick = arrive;
        int e;
        while ((e = tcp_connect(NET_IP, local, local, &c)) == -ETIMEDOUT) { }
        CHECK(e == 0);
        for (uint32_t at = 0; at < 100000 && c->state == ESTABLISHED; ) {
            int n = 1 + (int)roll(9000), w = tcp_write(c, at, (uint32_t)n < 100000 - at ? (uint32_t)n : 100000 - at, 0);
            CHECK(w > 0 || w == -ETIMEDOUT);
            if (w > 0) at += (uint32_t)w;
        }
        for (int i = 0; i < 100000 && (got < 100000 || c->snd_una != c->snd_end) && c->state == ESTABLISHED; i++) arrive(), tick();
        if (c->error == -ETIMEDOUT) {
            unlucky++;                            /* 連續 6 次都掉在路上：該放棄。讀到的還是要對 */
        } else {
            CHECK(got == 100000 && c->state == ESTABLISHED && (harm || again == 0));   /* 沒有掉，就一次都不能重送 */
        }
        tcp_close(c);
        for (int i = 0; i < 200 * PIT_HZ && used(); i++) arrive(), tick();
        CHECK(used() == 0);
        for (int i = 0; i < ROAD; i++) free(road[i].p), road[i].p = 0;
        if (failed != before) {
            printf("     （種子 %u：讀到 %u，重送 %u 段）\n", seed, got, again);
            return;
        }
    }
    CHECK(unlucky <= 4);
    if (unlucky > 4) printf("     （400 輪裡有 %d 輪一分鐘都沒有進展，放棄了）\n", unlucky);
}

/* ------------------------------------------------------------------ 等人來連（Step 48）*/
static void knocks(uint16_t sport) {   /* HIM:sport 送 SYN 來 */
    from(HIM, sport, TCP_SYN, irs, 0, 0);
}
static void answers(uint16_t sport) {  /* 我們回了 SYN＋ACK，他確認 */
    iss = ntohl(sent[nsent - 1].h.seq);
    CHECK(next_is(TCP_SYN | TCP_ACK, iss, irs + 1) && ntohs(sent[seen - 1].h.dst_port) == sport && sent[seen - 1].len == 0);
    from(HIM, sport, TCP_ACK, irs + 1, iss + 1, 0);
}
static struct listener *listen_here(uint32_t most) {
    struct listener *l = 0;
    CHECK(tcp_listen(local, most, &l) == 0 && l);
    return l;
}
static void comes_later(void) {        /* 程式睡在 accept 的時候，有人來了 */
    if (now % 10 == 3) knocks(6001);
    else if (now % 10 == 6 && seen < nsent) answers(6001);
}

static void test_accept(void) {
    begin("有人來連：握手我們做，程式只要領");
    struct listener *l = listen_here(4);
    struct tcp *c = 0, *d = 0;
    his_window = 700;
    his_options_len = 4;
    memcpy(his_options, (uint8_t[]){ 2, 4, 500 >> 8, 500 & 0xFF }, 4);
    knocks(6000);
    CHECK(used() == 1 && table[0].state == SYN_RCVD);
    interrupt_at = (int)now + 5;
    CHECK(tcp_accept(l, &c) == -EINTR);          /* 握手還沒做完的，不能領 */
    answers(6000);
    CHECK(quiet() && table[0].state == ESTABLISHED && table[0].held);
    from(HIM, 6000, TCP_ACK | TCP_PSH, irs + 1, iss + 1, 30);        /* 還沒有人領，他已經在說話了 */
    CHECK(next_is(TCP_ACK, iss + 1, irs + 31));
    CHECK(tcp_accept(l, &c) == 0 && c == &table[0] && !c->from);
    CHECK(tcp_read(c, 1000, 100, 0) == 30 && right(1000, 0, 30));
    CHECK(tcp_write(c, 0, 2000, 0) == 2000 && flows(0) == 500 && longest == 500);      /* 他的 SYN 說的 MSS 與視窗都要聽 */

    his_options_len = 0;
    each_tick = comes_later;                     /* 沒有人：睡到有人來為止 */
    CHECK(tcp_accept(l, &d) == 0 && d && d != c && d->peer_port == 6001);
    each_tick = 0;
    interrupt_at = (int)now + 5;
    CHECK(tcp_accept(l, &d) == -EINTR);
    struct connent e;
    CHECK(tcp_list(0, &e) && !strcmp(e.state, "LISTEN") && e.local == local && !e.peer && !tcp_list(1, &e));
    CHECK(tcp_list(LISTEN_MAX, &e) && !strcmp(e.state, "ESTABLISHED") && e.peer_port == 6000 && !tcp_list(LISTEN_MAX + TCP_MAX, &e));
    tcp_unlisten(l);
    CHECK(used() == 2 && c->state == ESTABLISHED && !tcp_list(0, &e));      /* 領走的不受影響 */
}

static void test_queue(void) {
    begin("排隊：滿了就不理新的，先來的先領");
    struct listener *l = listen_here(2);
    struct tcp *c[3];
    knocks(6000);
    uint32_t first = ntohl(sent[0].h.seq);
    seen = nsent;
    knocks(6001);
    answers(6001);                               /* 一個握手做到一半，一個做完：都算 */
    knocks(6002);
    CHECK(quiet() && used() == 2 && given == 2); /* 不回 RST，也不佔記憶體 */
    from(HIM, 6000, TCP_ACK, irs + 1, first + 1, 0);
    CHECK(tcp_accept(l, &c[0]) == 0 && c[0]->peer_port == 6000);
    knocks(6002);                                /* 他再問一次，有空位了 */
    answers(6002);
    CHECK(tcp_accept(l, &c[1]) == 0 && c[1]->peer_port == 6001 && tcp_accept(l, &c[2]) == 0 && c[2]->peer_port == 6002);

    begin("排隊：最多幾條，不是程式說多少就多少");
    l = listen_here(1000);
    for (uint16_t i = 0; i < 20; i++) knocks((uint16_t)(7000 + i));
    CHECK(used() == QUEUE_MAX && given == QUEUE_MAX && nsent == QUEUE_MAX);
    tcp_unlisten(l);
    CHECK(used() == 0 && given == 0);
    begin("排隊：0 條的當成 1 條");
    l = listen_here(0);
    knocks(6000);
    CHECK(used() == 1);

    begin("在聽的 port 也有上限");
    for (int i = 0; i < LISTEN_MAX; i++) CHECK(tcp_listen((uint16_t)(100 + i), 1, &l) == 0);
    CHECK(tcp_listen(200, 1, &l) == -ENOBUFS);
    tcp_unlisten(&listening[2]);
    CHECK(tcp_listen(200, 1, &l) == 0 && l == &listening[2]);
}

static void test_leaves_early(void) {
    begin("還沒有人領就走了");
    struct listener *l = listen_here(1);
    struct tcp *c = 0;
    knocks(6000);
    answers(6000);
    from(HIM, 6000, TCP_RST, irs + 1, 0, 0);
    CHECK(used() == 0 && given == 0);            /* 切掉的：當作沒來過，位子也空出來 */
    knocks(6001);
    from(HIM, 6001, TCP_RST, irs + 1, 0, 0);     /* 握手做到一半 */
    CHECK(used() == 0 && given == 0);
    seen = nsent;
    knocks(6002);
    answers(6002);
    from(HIM, 6002, TCP_ACK | TCP_FIN, irs + 1, iss + 1, 10);
    CHECK(next_is(TCP_ACK, iss + 1, irs + 12));
    CHECK(tcp_accept(l, &c) == 0 && c->state == CLOSE_WAIT);      /* 說完就好好關了的：他說的話還在，要領 */
    CHECK(tcp_read(c, 0, 100, 0) == 10 && tcp_read(c, 0, 100, 0) == 0);
    CHECK(tcp_write(c, 0, 5, 0) == 5 && flows(0) == 5);
    tcp_close(c);
    CHECK(c->state == LAST_ACK);

    begin("伺服器不聽了：還沒有人領的都切掉");
    l = listen_here(3);
    knocks(6000);
    answers(6000);
    knocks(6001);
    seen = nsent;
    tcp_unlisten(l);
    CHECK(nsent == seen + 2 && used() == 0 && given == 0 && next_is(TCP_RST | TCP_ACK, iss + 1, irs + 1));
    knocks(6002);
    CHECK(ntohs(sent[nsent - 1].h.dst_port) == 6002 && sent[nsent - 1].h.flags == (TCP_RST | TCP_ACK));
}

static void test_lost_answer(void) {
    begin("我們的 SYN＋ACK 掉了");
    struct listener *l = listen_here(1);
    knocks(6000);
    iss = ntohl(sent[0].h.seq);
    CHECK(next_is(TCP_SYN | TCP_ACK, iss, irs + 1));
    knocks(6000);                                /* 他先等不及：再回一次一樣的 */
    CHECK(next_is(TCP_SYN | TCP_ACK, iss, irs + 1) && quiet() && used() == 1);
    pass(PIT_HZ + 1);
    CHECK(next_is(TCP_SYN | TCP_ACK, iss, irs + 1));      /* 我們先等不及 */
    from(HIM, 6000, TCP_ACK, irs + 1, iss + 1, 20);       /* 他的 ACK 掉了，先到的是資料 */
    struct tcp *c = 0;
    CHECK(tcp_accept(l, &c) == 0 && tcp_read(c, 0, 100, 0) == 20);

    begin("問了就不見了的人，不能一直佔著位子");
    l = listen_here(1);
    knocks(6000);
    pass(16 * PIT_HZ);
    CHECK(used() == 0 && given == 0 && nsent == 4 && sent[3].h.flags == (TCP_SYN | TCP_ACK));
}

static void test_not_a_syn(void) {
    begin("在聽的 port，來的不是 SYN");
    listen_here(2);
    from(HIM, 6000, TCP_ACK, 5, 77, 3);
    CHECK(next_is(TCP_RST, 77, 0));
    from(HIM, 6000, TCP_SYN | TCP_ACK, 5, 77, 0);
    CHECK(next_is(TCP_RST, 77, 0));
    from(HIM, 6000, TCP_RST, 5, 0, 0);
    from(HIM, 6000, TCP_RST | TCP_SYN, 5, 0, 0);
    CHECK(quiet() && used() == 0);
    knocks(6000);                                /* 確認了我們沒送過的：不是他 */
    iss = ntohl(sent[nsent - 1].h.seq);
    seen = nsent;
    from(HIM, 6000, TCP_ACK, irs + 1, iss + 9, 0);
    CHECK(next_is(TCP_RST, iss + 9, 0) && table[0].state == SYN_RCVD);
    from(HIM, 6000, TCP_ACK, irs + 1, iss, 0);
    CHECK(table[0].state == SYN_RCVD);
}

static void test_same_port_again(void) {
    begin("TIME_WAIT 的時候，他用同一個 port 又來了");
    struct listener *l = listen_here(2);
    struct tcp *c = 0;
    knocks(6000);
    answers(6000);
    CHECK(tcp_accept(l, &c) == 0);
    c->snd_una = c->snd_nxt = c->snd_max = c->snd_end = first_seq(c) + 5000000;      /* 送得很快：序號跑到時鐘前面了 */
    uint32_t end = c->snd_max + 1;
    tcp_close(c);
    from(HIM, 6000, TCP_ACK | TCP_FIN, irs + 1, end, 0);
    CHECK(c->state == TIME_WAIT);
    seen = nsent;
    from(HIM, 6000, TCP_SYN, irs, 0, 0);         /* 遲到的舊 SYN：序號不在後面 */
    CHECK(next_is(TCP_ACK, end, irs + 2) && c->state == TIME_WAIT);
    knocks(6001);                                /* 佇列滿了：上一條用到第幾號，要留到真的換人的時候 */
    knocks(6002);
    from(HIM, 6000, TCP_SYN, irs + 1000, 0, 0);
    CHECK(c->state == TIME_WAIT && used() == 3);
    from(HIM, 6001, TCP_RST, irs + 1, 0, 0);
    from(HIM, 6000, TCP_SYN, irs + 1000, 0, 0);
    CHECK(used() == 2 && c->state == SYN_RCVD && c->from == l);
    CHECK((int32_t)(ntohl(sent[nsent - 1].h.seq) - end) >= 0 && ntohl(sent[nsent - 1].h.ack) == irs + 1001);

    begin("同上，可是沒有人在聽了");
    l = listen_here(2);
    knocks(6000);
    answers(6000);
    CHECK(tcp_accept(l, &c) == 0);
    tcp_close(c);
    from(HIM, 6000, TCP_ACK | TCP_FIN, irs + 1, iss + 2, 0);
    tcp_unlisten(l);
    from(HIM, 6000, TCP_SYN, irs + 1000, 0, 0);
    CHECK(c->state == TIME_WAIT);
}

static void test_write_connecting(void) {
    begin("還沒連上就寫：按 Ctrl+C 與期限都要有用");
    listen_here(1);
    knocks(6000);
    interrupt_at = (int)now + 5;
    CHECK(tcp_write(&table[0], 0, 10, 0) == -EINTR);
    CHECK(tcp_write(&table[0], 0, 10, 50) == -ETIMEDOUT);
}

static void test_never_closes(void) {
    begin("我們關了，他不關：視窗關了又開，還是只等 60 秒");
    struct tcp *c = open_to();
    tcp_close(c);
    his_window = 0;
    give(TCP_ACK, irs + 1, iss + 2);
    CHECK(c->state == FIN_WAIT_2);
    his_window = 8192;
    give(TCP_ACK, irs + 1, iss + 2);
    pass(FIN_WAIT_2_TICKS + 10);
    CHECK(used() == 0);
}

static int sips;
static uint32_t sipped;
static void sip(void) {                /* 每 3 秒才收 1000 個 */
    if (sips && now - sipped >= 3 * PIT_HZ) {
        sips--;
        sipped = now;
        give(TCP_ACK, irs + 1, table[0].snd_una + 1000);
    }
}
static void test_dup_still_says(void) {
    begin("收過的 FIN 又來一次，上面的確認是新的");      /* 兩邊幾乎同時關：他的 FIN 先送了，看到我們的才再送一次 */
    struct tcp *c = open_to();
    tcp_close(c);
    CHECK(next_is(TCP_FIN | TCP_ACK, iss + 1, irs + 1));
    give(TCP_FIN | TCP_ACK, irs + 1, iss + 1);
    CHECK(next_is(TCP_ACK, iss + 2, irs + 2) && c->state == CLOSING);
    give(TCP_FIN | TCP_ACK, irs + 1, iss + 2);
    CHECK(next_is(TCP_ACK, iss + 2, irs + 2) && c->state == TIME_WAIT);
    pass(3 * PIT_HZ);
    CHECK(quiet());                              /* 他確認過了，不用再送一次 FIN */

    begin("收過的資料又來一次，上面的確認是新的");
    c = open_to();
    CHECK(tcp_write(c, 0, 8192, 0) == 8192);
    seen = nsent;
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1, 10);
    from(HIM, 80, TCP_ACK, irs + 1, iss + 1 + 1460, 10);
    CHECK(c->snd_una == iss + 1 + 1460 && c->timed);
    give(TCP_RST, irs + 1, iss + 2000);          /* 收過的那一號的 RST 還是不聽 */
    CHECK(c->state == ESTABLISHED);
}

static void test_write_deadline(void) {
    begin("對方一直不收：write 有期限");
    struct tcp *c = open_to();
    his_window = 0;
    give(TCP_ACK, irs + 1, c->snd_una);          /* 他還在，只是一個都放不下 */
    CHECK(tcp_write(c, 0, 8192, 500) == 8192);
    uint32_t t = now;
    CHECK(tcp_write(c, 0, 100, 5 * PIT_HZ) == -ETIMEDOUT && now - t == 5 * PIT_HZ && c->state == ESTABLISHED);

    begin("對方收得慢：write 不算逾時");
    c = open_to();
    CHECK(tcp_write(c, 0, 8192, 500) == 8192);
    sips = 3;
    sipped = now;
    each_tick = sip;
    t = now;
    CHECK(tcp_write(c, 0, 20000, 5 * PIT_HZ) == 3000);    /* 後來不收了，寫進去的算數 */
    CHECK(now - t > 8 * PIT_HZ);
}

int main(void) {
    test_we_close_first();
    test_they_close_first();
    test_both_close();
    test_connect();
    test_gone_already();
    test_read_early();
    test_same_numbers();
    test_cross();
    test_reset();
    test_wrap();
    test_give_up();
    test_full();
    test_names();
    test_first_seq();
    test_read();
    test_our_window();
    test_write();
    test_old_window();
    test_last_words();
    test_broken();
    test_options();
    test_resend();
    test_measure();
    test_later();
    test_three_dups();
    test_far();
    test_cwnd();
    test_probe();
    test_accept();
    test_queue();
    test_leaves_early();
    test_lost_answer();
    test_not_a_syn();
    test_same_port_again();
    test_dup_still_says();
    test_never_closes();
    test_write_connecting();
    test_write_deadline();
    test_bad_road();
    begin("最後");
    printf(failed ? "FAIL: %d 個地方不對\n" : "PASS: tcp.c 的每一條路都對\n", failed);
    return failed != 0;
}
