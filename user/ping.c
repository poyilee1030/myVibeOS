/* =============================================================================
 * ping.c — 問一個位址「你在嗎」四次（Step 32）
 * =============================================================================
 *  ping 10.0.2.2：每秒送一個 ICMP echo，對方原封不動送回來。這裡只寫種類、序號與內容；
 *  識別碼與檢查和由 kernel 填，所以同時跑好幾個 ping 也不會收到別人的。
 *  時間只準到一個 tick（10 ms）：比一個 tick 快就說 <10 ms，不編一個更精確的數字。
 *  結束碼：有收到回應 0，遲到的也算；一個都沒有、或根本送不出去 1。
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

static int same(const struct echo *got, const struct echo *sent, int n) {
    if (n != (int)sizeof *sent) return 0;
    for (int i = 0; i < BODY; i++) {
        if (got->body[i] != sent->body[i]) return 0;
    }
    return 1;
}

/* 等這一次的回應，收到就在 back 記下是第幾次的。前一次的可能遲到，那不是這一次的答案：說一聲、也記下來，繼續等 */
static void wait_answer(int fd, const struct echo *sent, unsigned start, unsigned char *back) {
    struct echo got;
    for (;;) {
        int n = read(fd, (char *)&got, sizeof got);
        if (n < 0) {
            puts(n == -ETIMEDOUT ? "no answer\n" : "read failed\n");
            return;
        }
        if (n < 8 || got.seq[1] != sent->seq[1] || got.seq[0] != sent->seq[0]) {
            puts("(a late one) ");
            if (n >= 8 && got.seq[0] == 0 && got.seq[1] < sent->seq[1]) back[got.seq[1]] = 1;
            continue;
        }
        unsigned ms = now_ms() - start;
        if (!same(&got, sent, n)) {
            puts("the answer is not what we sent\n");
            return;
        }
        putd(BODY);
        puts(" bytes back in ");
        if (ms) putd((int)ms); else puts("<10");
        puts(" ms\n");
        back[sent->seq[1]] = 1;
        return;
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
    unsigned char back[COUNT + 1] = { 0 };
    int sent = 0, answered = 0;
    for (int seq = 1; seq <= COUNT; seq++) {
        struct echo m = { .type = 8, .seq = { 0, (unsigned char)seq } };
        for (int i = 0; i < BODY; i++) m.body[i] = (unsigned char)(' ' + i + seq);
        unsigned start = now_ms();
        int n = write(fd, (char *)&m, sizeof m);
        if (n == -EHOSTUNREACH && !sent) {   /* 問不到下一站的 MAC（或沒有網卡）：再問三次也一樣 */
            eputs("ping: ");
            eputs(argv[1]);
            eputs(": cannot be reached (no answer to ARP)\n");
            return 1;
        }
        puts("seq ");
        putd(seq);
        puts(": ");
        if (n < 0) {                   /* 網卡剛好忙，或對方剛剛不見了：這一次不算，下一次再試 */
            puts("cannot send\n");
        } else {
            sent++;
            wait_answer(fd, &m, start, back);
        }
        unsigned took = now_ms() - start;
        if (seq < COUNT && took < 1000) sleep((int)(1000 - took));
    }
    for (int seq = 1; seq <= COUNT; seq++) answered += back[seq];
    putip(ip);
    puts(": ");
    putd(sent);
    puts(" sent, ");
    putd(answered);
    puts(" answered\n");
    return answered == 0;
}
