/* =============================================================================
 * test_user.c — 在主機上跑 user/ 的程式，配一個假的 kernel（階段八補審）
 * =============================================================================
 *  有些情況在 QEMU 裡等不到：網卡忙到送不出去、回應每次都慢 1.2 秒、磁碟剛好在這一行滿了。
 *  Step 47 起也跑 get.c：同一份回應，每次 read 給幾個 byte 都要讀得一樣。
 *  ping.c、host.c、dns.c、get.c 照原樣編譯，只有 syscall3 換成這裡的：時間是假的（睡覺與等待直接往前跳），
 *  網路照每一個測試排好的劇本回答。
 *  用法：make user-test
 * ========================================================================== */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "syscall_nr.h"

int ping_main(int argc, char **argv);
int host_main(int argc, char **argv);
int get_main(int argc, char **argv);
int resolve(const char *name, unsigned *ip);
const char *resolve_error(int e);

static struct {
    unsigned now;                      /* 毫秒 */
    int busy_from, busy_count;         /* 第幾次送開始、連續幾次送不出去（-ENOBUFS）*/
    int unreachable_from;              /* 第幾次送起回 -EHOSTUNREACH；0 = 不會 */
    int echo_delay;                    /* ping 的回應多久才到 */
    int echo_broken;                   /* 回應的內容被改過 */
    int echo_wrong;                    /* 一直來序號不對的回應，每隔這麼久一個 */
    int stray_every;                   /* DNS：真的回答不來，每隔這麼久來一個識別碼不對的 */
    int disk_full;                     /* 寫 fd 1 都失敗 */
    const char *page;                  /* TCP：對方送的 */
    int page_len, piece;               /* 有幾個 byte；一次 read 最多給幾個（0 = 都給）*/
    int page_end;                      /* 送完之後 read 回什麼：0 = 檔尾 */
    int refuse;                        /* connect 回什麼 */
    int cut_early;                     /* TCP：一連上就被切斷，寫的時候才發現 */
    void (*answer)(unsigned char *msg, int *len);   /* DNS：把問題改成回答 */
} k;
static int tries, on_wire, kind, limit;
static int out_writes, err_writes;
static long pipe_action;                       /* SIGPIPE 現在怎麼辦；pipe_deaths：被它結束幾次 */
static int pipe_deaths;
static char out[4096], err[4096], asked[2048];
static int asked_len, page_at, dialed;         /* 送給網站的；它送到哪裡了；連到哪個 port */
static struct { unsigned at; int len; unsigned char data[600]; } mail[64];
static int mails, taken;

static void deliver(unsigned after, const void *data, int len) {
    mail[mails].at = k.now + after;
    mail[mails].len = len;
    memcpy(mail[mails++].data, data, (size_t)len);
}

static int sock_write(const unsigned char *p, int len) {
    if (kind == SOCK_TCP) {
        if (k.cut_early) {
            pipe_deaths += pipe_action != SIG_IGN;    /* 沒有忽略的話，程式到這裡就沒了 */
            return -EPIPE;
        }
        int part = len > 20 ? 20 : len;               /* 一次收不完：write 可以只寫一部分 */
        memcpy(asked + asked_len, p, (size_t)part);
        asked_len += part;
        asked[asked_len] = 0;
        return part;
    }
    int n = ++tries;
    if (k.busy_from && n >= k.busy_from && n < k.busy_from + k.busy_count) return -ENOBUFS;
    if (k.unreachable_from && n >= k.unreachable_from) return -EHOSTUNREACH;
    on_wire++;
    unsigned char m[600];
    memcpy(m, p, (size_t)len);
    if (kind == SOCK_PING) {
        m[0] = 0;
        if (k.echo_broken) m[20] ^= 1;
        if (k.echo_wrong) m[7] = 99;
        for (int i = 1; k.echo_wrong && i < 15; i++) deliver((unsigned)(i * k.echo_wrong), m, len);
        deliver((unsigned)k.echo_delay, m, len);
    } else if (k.stray_every) {
        m[0] ^= 1;
        m[2] |= 0x80;
        for (int i = 1; i <= 12; i++) deliver((unsigned)(i * k.stray_every), m, len);
    } else if (k.answer) {
        k.answer(m, &len);
        deliver(1, m, len);
    }
    return len;
}

static int sock_read(char *to, int len) {
    if (kind == SOCK_TCP) {
        int n = k.page_len - page_at;
        if (n == 0) return k.page_end;
        if (k.piece && n > k.piece) n = k.piece;
        if (n > len) n = len;
        memcpy(to, k.page + page_at, (size_t)n);
        page_at += n;
        return n;
    }
    if (taken < mails && mail[taken].at <= k.now + (unsigned)limit) {
        if (mail[taken].at > k.now) k.now = mail[taken].at;
        int n = mail[taken].len < len ? mail[taken].len : len;
        memcpy(to, mail[taken++].data, (size_t)n);
        return n;
    }
    k.now += (unsigned)limit;
    return -ETIMEDOUT;
}

int syscall3(int n, long a, long b, long c) {
    switch (n) {
    case SYS_WRITE:
        if (a == 5) return sock_write((const unsigned char *)b, (int)c);
        if (a == 1 && k.disk_full) return -ENOSPC;
        strncat(a == 1 ? out : err, (const char *)b, (size_t)c);
        (*(a == 1 ? &out_writes : &err_writes))++;
        return (int)c;
    case SYS_READ:    return sock_read((char *)b, (int)c);
    case SYS_OPEN:    return -ENOENT;                      /* 沒有 DNS.TXT */
    case SYS_CLOSE:   return 0;
    case SYS_GETPID:  return 7;
    case SYS_SIGNAL:  if (a == SIGPIPE) pipe_action = b; return 0;
    case SYS_SLEEP:   k.now += (unsigned)a; return 0;
    case SYS_SOCKET:  kind = (int)a; limit = (int)b; return 5;
    case SYS_CONNECT: dialed = (int)c; return kind == SOCK_TCP ? k.refuse : 0;
    case SYS_SYSINFO: {
        struct sysinfo s = { .ticks = k.now / 10, .hz = 100 };
        *(struct sysinfo *)a = s;
        return 0;
    }
    }
    printf("test_user: unexpected system call %d\n", n);
    return -ENOSYS;
}

static int failed;

static void check(const char *what, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) printf("     stdout: %s     stderr: %s     sent %d, clock %u ms\n", out, err, on_wire, k.now);
    failed |= !ok;
}

static void reset(void) {
    memset(&k, 0, sizeof k);
    k.now = 1000;
    k.echo_delay = 1;
    asked_len = page_at = dialed = 0;
    asked[0] = 0;
    pipe_action = SIG_DFL;
    pipe_deaths = 0;
    tries = on_wire = mails = taken = out_writes = err_writes = 0;
    out[0] = err[0] = 0;
}

static int ping(void) { return ping_main(2, (char *[]){ "ping", "10.0.2.2", 0 }); }
static int host(char *name) { return host_main(2, (char *[]){ "host", name, 0 }); }

static int get(const char *url, const char *page) {
    k.page = page;
    k.page_len = (int)strlen(page);
    return get_main(2, (char *[]){ "get", (char *)url, 0 });
}
/* 每次 read 給 1 個、2 個……到整份，結果都要一樣 */
static int every_way(const char *page, int code, const char *body, const char *says) {
    for (int piece = 1; piece <= (int)strlen(page) + 1; piece++) {
        int end = k.page_end;
        reset();
        k.page_end = end;
        k.piece = piece;
        if (get("http://10.0.2.2/x", page) != code || strcmp(out, body) || !strstr(err, says)) {
            printf("     %d bytes at a time:\n", piece);
            return 0;
        }
    }
    return 1;
}

/* DNS 的回答：問題原封不動，後面接一筆。名字用指標指回問題 */
static void put(unsigned char *m, int *len, int count, const void *records, int n) {
    m[2] = 0x81;
    m[3] = 0x80;
    m[7] = (unsigned char)count;
    memcpy(m + *len, records, (size_t)n);
    *len += n;
}
static void good(unsigned char *m, int *len) { put(m, len, 1, "\xc0\x0c\0\1\0\1\0\0\0\x3c\0\4\xc0\0\2\1", 16); }
static void chaos(unsigned char *m, int *len) { put(m, len, 1, "\xc0\x0c\0\1\0\3\0\0\0\x3c\0\4\xc0\0\2\1", 16); }
static void refused(unsigned char *m, int *len) { put(m, len, 0, "", 0); m[3] |= 5; }
/* CNAME 說自己 0 bytes，後面接著一筆位址：名字會讀到別人的格子裡 */
static void empty_alias(unsigned char *m, int *len) {
    put(m, len, 2, "\xc0\x0c\0\5\0\1\0\0\0\x3c\0\0" "\1x\0\0\1\0\1\0\0\0\x3c\0\4\xc0\0\2\1", 12 + 17);
}

int main(void) {
    unsigned ip = 0;
    int r;

    reset();
    r = ping();
    check("ping: four answers", r == 0 && strstr(out, "10.0.2.2: 4 sent, 4 answered"));

    reset();
    k.busy_from = 3, k.busy_count = 1;
    r = ping();
    check("ping: the card is busy once: go on with the next one", r == 0 && on_wire == 3 && strstr(out, "10.0.2.2: 3 sent, 3 answered"));

    reset();
    k.unreachable_from = 1;
    r = ping();
    check("ping: nobody has that address: stop at once", r == 1 && tries == 1 && strstr(err, "cannot be reached"));

    reset();
    k.unreachable_from = 3;
    r = ping();
    check("ping: unreachable after two answers: still a summary, exit code 0", r == 0 && strstr(out, "10.0.2.2: 2 sent, 2 answered"));

    reset();
    k.echo_delay = 1200;
    r = ping();
    check("ping: every answer takes 1.2 s: the late ones count", r == 0 && strstr(out, "10.0.2.2: 4 sent, 3 answered"));

    reset();
    k.echo_delay = 1200, k.echo_broken = 1;
    r = ping();
    check("ping: late and not what we sent: does not count", r == 1 && strstr(out, "10.0.2.2: 4 sent, 0 answered"));

    reset();
    k.echo_wrong = 500;
    r = ping();
    check("ping: wrong ones keep coming: still one second each", r == 1 && k.now - 1000 <= 4500);

    reset();
    k.answer = good;
    r = host("a.test");
    check("host: a good answer", r == 0 && !strcmp(out, "a.test has address 192.0.2.1\n"));

    reset();
    k.answer = refused;
    r = host("a.test");
    check("host: an error is one write, so two processes cannot mix theirs", r == 1 && err_writes == 1 && !strcmp(err, "host: a.test: the name server could not answer\n"));

    reset();
    k.answer = good;
    k.busy_from = 1, k.busy_count = 5;
    r = resolve("a.test", &ip);
    check("dns: the card is busy five times: not a lost packet", r == 0 && ip == 0xC0000201u);

    reset();
    k.busy_from = 1, k.busy_count = 100000;
    r = resolve("a.test", &ip);
    check("dns: nothing was ever sent: do not blame the name server", r != 0 && !strcmp(resolve_error(r), "cannot reach the name server") && k.now < 11000);

    reset();
    k.stray_every = 1900;
    r = resolve("a.test", &ip);
    check("dns: wrong answers do not put off asking again", r != 0 && on_wire == 3 && k.now - 1000 <= 6500);

    reset();
    k.answer = good;
    r = host("10.0.2.2");
    check("host: an address is not a name, and nothing is asked", r == 1 && on_wire == 0 && strstr(err, "only numbers: not a name"));
    reset();
    r = host(".");
    check("host: a dot alone is not a number", r == 1 && on_wire == 0 && strstr(err, "no such name"));

    reset();
    k.answer = chaos;
    r = resolve("a.test", &ip);
    check("dns: an address of another class is not an address", r != 0 && !strcmp(resolve_error(r), "the name exists, but it has no address"));

    reset();
    k.answer = empty_alias;
    r = resolve("a.test", &ip);
    check("dns: an alias longer than its record is a bad answer", r != 0 && !strcmp(resolve_error(r), "the answer makes no sense"));

    reset();
    r = get("http://10.0.2.2:8000/a/b.txt?q=1#part", "HTTP/1.0 200 OK\r\nContent-Length: 5\r\n\r\nhello");
    check("get: the request", r == 0 && dialed == 8000 && !strcmp(asked, "GET /a/b.txt?q=1 HTTP/1.0\r\nHost: 10.0.2.2:8000\r\nUser-Agent: myVibeOS\r\nConnection: close\r\n\r\n"));
    check("get: the body goes to stdout, the rest to stderr", !strcmp(out, "hello") && !strcmp(err, "get: 5 bytes\n"));
    reset();
    r = get("10.0.2.2?q", "HTTP/1.0 200 OK\r\n\r\n");
    check("get: no path means the front page, no port means 80", r == 0 && dialed == 80 && strstr(asked, "GET /?q HTTP/1.0\r\nHost: 10.0.2.2\r\n") == asked);
    reset();
    k.answer = good;
    check("get: not an address: ask DNS", get("http://a.test/", "") == 1 && on_wire == 1);

    static const char *const bad_urls[] = { "https://10.0.2.2/", "http://", "http:///x", "http://10.0.2.2:/", "http://10.0.2.2:0/", "http://10.0.2.2:65536/", "http://10.0.2.2:4294967376/", "http://10.0.2.2:8o/" };
    for (unsigned i = 0; i < sizeof bad_urls / sizeof *bad_urls; i++) {
        reset();
        check(bad_urls[i], get(bad_urls[i], "") == 1 && !dialed && strstr(err, i ? "not an address" : "encryption"));
    }
    static char longest[1200];
    memset(longest, 'a', sizeof longest - 1);
    memcpy(longest, "10.0.2.2/", 9);
    reset();
    check("get: a path that does not fit", get(longest, "") == 1 && !dialed && strstr(err, "too long"));
    longest[8] = 'a';
    reset();
    check("get: a name that does not fit", get(longest, "") == 1 && !dialed && strstr(err, "too long"));

    k.page_end = 0;
    check("get: headers in any case, read in any pieces", every_way("HTTP/1.1 200 Fine\r\nServer: x\r\ncOnTeNt-LeNgTh:\t 7 \r\nX-Content-Length: 3\r\nContent: 3\r\n\r\n\r\nhi\r\n!extra", 0, "\r\nhi\r\n!", "get: 7 bytes\n"));
    check("get: no length: until the end", every_way("HTTP/1.0 200 OK\r\n\r\nall of it", 0, "all of it", "get: 9 bytes\n"));
    check("get: lines that end with \\n alone", every_way("HTTP/1.0 200\nContent-Length: 2\n\nok", 0, "ok", "get: 2 bytes\n"));
    check("get: an empty page", every_way("HTTP/1.0 200 OK\r\nContent-Length: 0\r\n\r\n", 0, "", "get: 0 bytes\n"));
    check("get: fewer bytes than promised", every_way("HTTP/1.0 200 OK\r\nContent-Length: 10\r\n\r\nhalf", 1, "half", "ended after 4 of 10 bytes"));
    check("get: not found: the page about it is not written out", every_way("HTTP/1.0 404 Not Found\r\nContent-Length: 4\r\n\r\noops", 1, "", "/x: 404 Not Found\n"));
    check("get: moved: say where", every_way("HTTP/1.0 301 Moved\r\nLocation: http://b.test/y\r\n\r\n", 1, "", "301 Moved, it is now at http://b.test/y\n"));
    check("get: what they wrote cannot move the cursor", every_way("HTTP/1.0 500 a\033[2Jb\001\r\n\r\n", 1, "", "500 a?[2Jb?\n"));
    check("get: chunks", every_way("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n", 1, "", "chunks"));
    check("get: not HTTP", every_way("220 mail server ready\r\n", 1, "", "not a web server"));
    check("get: a length that makes no sense", every_way("HTTP/1.0 200 OK\r\nContent-Length: 99999999999\r\n\r\nx", 1, "", "no sense") && every_way("HTTP/1.0 200 OK\r\nContent-Length: -1\r\n\r\nx", 1, "", "no sense")
          && every_way("HTTP/1.0 200 OK\r\nContent-Length: 1x\r\n\r\nx", 1, "", "no sense"));
    check("get: it ends in the headers", every_way("HTTP/1.0 200 OK\r\nContent-Le", 1, "", "in the middle of the headers"));
    check("get: chunks we do not have to read", every_way("HTTP/1.1 301 Moved\r\nTransfer-Encoding: chunked\r\nLocation: /y\r\n\r\n", 1, "", "301 Moved, it is now at /y\n")
          && every_way("HTTP/1.1 404 No\r\nContent-Length: x\r\n\r\n", 1, "", "404 No\n"));
    check("get: two lengths: wrong if they differ", every_way("HTTP/1.0 200 OK\r\nContent-Length: 9\r\nContent-Length: 2\r\n\r\nok1234567", 1, "", "no sense")
          && every_way("HTTP/1.0 200 OK\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\nok", 0, "ok", "get: 2 bytes\n"));
    check("get: a few words, no line", every_way("hello", 1, "", "not a web server"));
    check("get: it ends before anything", every_way("", 1, "", "they just closed"));
    k.page_end = -ECONNRESET;
    check("get: cut in the body", every_way("HTTP/1.0 200 OK\r\n\r\nhalf", 1, "half", "the connection was cut"));
    reset();
    k.cut_early = 1;
    check("get: cut before we could ask", get("10.0.2.2/", "") == 1 && !pipe_deaths && strstr(err, "the connection was cut"));
    reset();
    check("get: SIGPIPE is back before the body", get("10.0.2.2/", "HTTP/1.0 200 OK\r\n\r\nx") == 0 && pipe_action == SIG_DFL);
    reset();
    k.refuse = -ECONNREFUSED;
    check("get: nobody is listening", get("10.0.2.2:81/", "") == 1 && strstr(err, "nobody is listening"));
    static char endless[40000];            /* 標頭一直來，沒有空行 */
    memset(endless, 'h', sizeof endless - 1);
    memcpy(endless, "HTTP/1.0 200 OK\r\n", 17);
    reset();
    check("get: headers without an end", get("10.0.2.2/", endless) == 1 && page_at < 39000 && !out[0] && strstr(err, "never end"));
    strcpy(endless + 900, "\r\nContent-Length: 3\r\n\r\nyes");
    reset();
    check("get: a header longer than we keep", get("10.0.2.2/", endless) == 0 && !strcmp(out, "yes"));

    reset();                               /* 放最後：out_error 記住第一個錯誤，不會自己清掉 */
    k.answer = good;
    k.disk_full = 1;
    r = host("a.test");
    check("host: the disk is full: say so, exit code 1", r == 1 && strstr(err, "write error"));
    reset();
    k.disk_full = 1;
    check("get: the disk is full: say so, exit code 1", get("10.0.2.2/", "HTTP/1.0 200 OK\r\n\r\nx") == 1 && strstr(err, "write error"));

    printf(failed ? "FAIL\n" : "PASS: user-test\n");
    return failed;
}
