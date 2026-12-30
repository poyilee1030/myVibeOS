/* =============================================================================
 * ping.c — 問一個位址「你在嗎」四次（Step 32）
 * =============================================================================
 *  ping 10.0.2.2：每秒送一個 ICMP echo，對方原封不動送回來。這裡只寫種類、序號與內容；
 *  識別碼與檢查和由 kernel 填，所以同時跑好幾個 ping 也不會收到別人的。
 *  時間只準到一個 tick（10 ms）：比一個 tick 快就說 <10 ms，不編一個更精確的數字。
 *  結束碼：有收到回應 0；一個都沒有、或根本送不出去 1。
 * ========================================================================== */
#include "ulib.h"

#define COUNT 4
#define BODY  56

struct echo {                          /* ICMP echo：type 8 = 問、0 = 答 */
    unsigned char  type, code;
    unsigned short sum, id;            /* kernel 填 */
    unsigned char  seq[2];             /* 高位在前 */
    unsigned char  body[BODY];
};

static unsigned now(void) {            /* 開機到現在幾毫秒 */
    struct sysinfo s;
    sysinfo(&s);
    return s.ticks * (1000 / s.hz);
}

static int same(const struct echo *got, const struct echo *sent, int n) {
    if (n != (int)sizeof *sent) return 0;
    for (int i = 0; i < BODY; i++) {
        if (got->body[i] != sent->body[i]) return 0;
    }
    return 1;
}

/* 等這一次的回應。前一次的可能遲到，那不是這一次的答案：說一聲，繼續等 */
static int wait_answer(int fd, const struct echo *sent, unsigned start) {
    struct echo got;
    for (;;) {
        int n = read(fd, (char *)&got, sizeof got);
        if (n < 0) {
            puts(n == -ETIMEDOUT ? "no answer\n" : "read failed\n");
            return 0;
        }
        if (n < 8 || got.seq[1] != sent->seq[1] || got.seq[0] != sent->seq[0]) {
            puts("(a late one) ");
            continue;
        }
        unsigned ms = now() - start;
        if (!same(&got, sent, n)) {
            puts("the answer is not what we sent\n");
            return 0;
        }
        putd(BODY);
        puts(" bytes back in ");
        if (ms) putd((int)ms); else puts("<10");
        puts(" ms\n");
        return 1;
    }
}

int main(int argc, char **argv) {
    if (argc != 2) {
        eputs("usage: ping ADDRESS or ping NAME, for example ping 10.0.2.2\n");
        return 1;
    }
    unsigned ip = parse_ip(argv[1]);
    int e = ip ? 0 : resolve(argv[1], &ip);   /* Step 33：不是四個數字就當成名字去查 */
    if (e) {
        eputs("ping: ");
        eputs(argv[1]);
        eputs(": ");
        eputs(resolve_error(e));
        eputs("\n");
        return 1;
    }
    int fd = socket(SOCK_PING, 1000);
    e = fd < 0 ? fd : connect(fd, ip, 0);
    if (e < 0) {
        eputs("ping: cannot use that address (");
        eputd(e);
        eputs(")\n");
        return 1;
    }
    int answered = 0;
    for (int seq = 1; seq <= COUNT; seq++) {
        struct echo m = { .type = 8, .seq = { 0, (unsigned char)seq } };
        for (int i = 0; i < BODY; i++) m.body[i] = (unsigned char)(' ' + i + seq);
        unsigned start = now();
        int n = write(fd, (char *)&m, sizeof m);
        if (n < 0) {                   /* 問不到下一站的 MAC（或沒有網卡）：再問三次也一樣 */
            eputs("ping: ");
            eputs(argv[1]);
            eputs(n == -EHOSTUNREACH ? ": cannot be reached (no answer to ARP)\n" : ": cannot send\n");
            return 1;
        }
        puts("seq ");
        putd(seq);
        puts(": ");
        answered += wait_answer(fd, &m, start);
        unsigned took = now() - start;
        if (seq < COUNT && took < 1000) sleep((int)(1000 - took));
    }
    putip(ip);
    puts(": ");
    putd(COUNT);
    puts(" sent, ");
    putd(answered);
    puts(" answered\n");
    return answered == 0;
}
