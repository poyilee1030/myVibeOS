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
void wake_all(struct wait_queue *q) { (void)q; woken = 1; }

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

int ip_reply(uint32_t dst, int proto, uint8_t *frame, uint32_t len) {
    uint8_t *p = frame + IP_SPACE;
    CHECK(proto == IP_TCP && len >= TCP_HLEN && nsent < 4096);
    CHECK(sum_end(add(sum_pseudo(NET_IP, dst, IP_TCP, len), p, len)) == 0);
    sent[nsent].dst = dst;
    memcpy(&sent[nsent].h, p, TCP_HLEN);
    uint32_t hlen = (sent[nsent].h.off >> 4) * 4u;
    sent[nsent].len = len - hlen;
    memcpy(sent[nsent++].data, p + hlen, len - hlen);
    return 0;
}
int ip_send(uint32_t dst, int proto, uint8_t *frame, uint32_t len) {
    return unreachable ? -EHOSTUNREACH : ip_reply(dst, proto, frame, len);
}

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
    (void)q;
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

/* src:sport 寄來一段。內容放在剛好那麼大的記憶體裡：多讀一個 byte，sanitizer 就會說 */
static void from(uint32_t src, uint16_t sport, uint8_t flags, uint32_t seq, uint32_t ack, uint32_t len) {
    uint8_t *m = calloc(1, TCP_HLEN + len);
    struct tcp_hdr *h = (struct tcp_hdr *)m;
    *h = (struct tcp_hdr){ .src_port = htons(sport), .dst_port = htons(local), .seq = htonl(seq), .ack = htonl(ack), .off = 5 << 4,
                           .flags = flags, .window = htons(8192) };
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

static uint32_t iss, irs;              /* 我們的、對方的起始序號 */
static void accept_it(void) {
    if (seen == nsent) return;
    iss = ntohl(sent[nsent - 1].h.seq);
    CHECK(next_is(TCP_SYN, iss, 0));
    give(TCP_SYN | TCP_ACK, irs, iss + 1);
    CHECK(next_is(TCP_ACK, iss + 1, irs + 1));
}

static void begin(const char *name) {
    testing = name;
    memset(table, 0, sizeof table);
    nsent = seen = netd_timed = unreachable = interrupt_at = 0;
    each_tick = 0;
    irs = 7000;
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
    CHECK(tcp_read_end(c, 0) == 0);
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
    CHECK(tcp_connect(HIM, 80, local, &c) == 0 && c && tcp_read_end(c, 0) == -ECONNRESET);
}

static void test_read_early(void) {
    begin("別的行程在還沒連上的時候就 read：要等，不能說結束了");
    struct tcp *c = &table[0];
    *c = (struct tcp){ .state = SYN_SENT, .held = 1, .peer = HIM, .peer_port = 80, .local = local };
    CHECK(tcp_read_end(c, 20) == -ETIMEDOUT);
    c->state = SYN_RCVD;
    CHECK(tcp_read_end(c, 20) == -ETIMEDOUT);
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
    struct tcp *c = 0;
    each_tick = half_way;
    CHECK(tcp_connect(HIM, 80, local, &c) == -EINTR && used() == 1);
    each_tick = 0;
    CHECK(tcp_connect(HIM, 80, local, &c) == -EBUSY && c == 0 && used() == 1);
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
    give(TCP_RST, irs + 500, 0);
    CHECK(c->state == ESTABLISHED && quiet());
    give(TCP_RST, irs + 1, 0);
    CHECK(tcp_read_end(c, 0) == -ECONNRESET && used() == 1);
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
    from(HIM, 80, TCP_FIN | TCP_ACK, irs + 1, iss + 1, 3);    /* FIN 前面還有 3 bytes，我們沒有地方放：兩個都不能收 */
    CHECK(c->state == ESTABLISHED && next_is(TCP_ACK, iss + 1, irs + 1));
    give(TCP_FIN, irs + 1, 0);                    /* 沒有 ACK：不看 */
    CHECK(c->state == ESTABLISHED && quiet());
}

static void test_wrap(void) {
    begin("序號繞回 0");
    irs = 0xFFFFFFFF;                             /* 對方的 SYN 是最後一號，下一號就是 0 */
    struct tcp *c = open_to();
    c->snd_una = c->snd_nxt = iss = 0xFFFFFFFF;   /* 我們的 FIN 也是 */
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
        CHECK(used() == 1);
        pass(61 * PIT_HZ);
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
    CHECK(tcp_list(0, &e) == 1 && e.local == local && e.peer == HIM && e.peer_port == 80 && !strcmp(e.state, "ESTABLISHED"));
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
        memset(table, 0, sizeof table);
        open_to();
        CHECK(i == 0 || (int32_t)(iss - was) > 0);
    }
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
    printf(failed ? "FAIL: %d 個地方不對\n" : "PASS: tcp.c 的每一條路都對\n", failed);
    return failed != 0;
}
