/* =============================================================================
 * sock.c — socket 的規則（Step 32、33 的開機測試；kernel 的 run_checked 跑它，結束碼 0 = 全部正確）
 * =============================================================================
 *  ping.c 只走得到順利的路；這裡走其他的：用錯了要拿到對的錯誤碼、兩個 socket 各收各的、
 *  滿了要丟、太大要拒絕、忘了關也不會漏記憶體。
 * ========================================================================== */
#include "ulib.h"

#define GATEWAY IP4(10, 0, 2, 2)
#define DNS     IP4(10, 0, 2, 3)
#define ME      IP4(10, 0, 2, 15)
#define FAR     IP4(192, 0, 2, 1)      /* 保留給文件用的位址，外面不會有人：只看它有沒有交給閘道 */

static unsigned char out[1600], in[1600];
static int bad;

static void show(const char *what, int v) {
    puts(what);
    putd(v);
}

static void check(int ok) {
    puts(ok ? "\n" : "  <-- WRONG\n");
    bad |= !ok;
}

/* 送一個 echo：8 bytes 標頭加 n bytes 內容，每個 byte 都是 mark */
static int ask(int fd, int seq, int mark, int n) {
    for (int i = 0; i < 8 + n; i++) out[i] = i < 8 ? 0 : (unsigned char)mark;
    out[0] = 8;
    out[7] = (unsigned char)seq;
    return write(fd, (char *)out, 8 + n);
}

/* 收一個回應：是 seq、內容全是 mark、長度對就回 1 */
static int answered(int fd, int seq, int mark, int n) {
    int got = read(fd, (char *)in, sizeof in);
    if (got != 8 + n || in[0] != 0 || in[7] != seq) return 0;
    for (int i = 8; i < got; i++) {
        if (in[i] != mark) return 0;
    }
    return 1;
}

static int ping_socket(unsigned ip, int timeout) {
    int fd = socket(SOCK_PING, timeout);
    if (connect(fd, ip, 0) != 0) bad = 1;
    return fd;
}

static void wrong_use(void) {
    int a = socket(99, 0), b = socket(SOCK_PING, -1);
    int fd = socket(SOCK_PING, 100);
    int r = read(fd, (char *)in, 8), w = ask(fd, 1, 'x', 8);
    show("sock: socket(99) = ", a);
    show(", timeout -1 = ", b);
    show("; before connect: read = ", r);
    show(", write = ", w);
    check(a == -EINVAL && b == -EINVAL && r == -ENOTCONN && w == -ENOTCONN);

    static const unsigned nobody[] = { 0, IP4(127, 0, 0, 1), IP4(224, 0, 0, 1), IP4(10, 0, 2, 0), IP4(10, 0, 2, 255), 0xFFFFFFFFu };
    int refused = 0;
    for (int i = 0; i < 6; i++) refused += connect(fd, nobody[i], 0) == -EINVAL;
    int c1 = connect(1, GATEWAY, 0), c9 = connect(7, GATEWAY, 0);
    show("sock: connect(stdout) = ", c1);
    show(", connect(7) = ", c9);
    show("; addresses that are not one machine: ", refused);
    puts(" of 6 refused");
    check(c1 == -ENOTSOCK && c9 == -EBADF && refused == 6);

    connect(fd, GATEWAY, 80);          /* ping 沒有 port，給了也不看：下面照樣收得到 */
    int s = write(fd, (char *)out, 7), big = ask(fd, 1, 'x', 1473);
    out[0] = 0;
    int reply = write(fd, (char *)out, 16);
    int p = write(fd, (char *)0x100000, 16);
    ask(fd, 1, 'x', 8);
    int q = read(fd, (char *)0x100000, 16), none = read(fd, (char *)in, 0), still = answered(fd, 1, 'x', 8);
    show("sock: write 7 bytes = ", s);
    show(", 1481 bytes = ", big);
    show(", not a question = ", reply);
    show("; kernel pointer: write = ", p);
    show(", read = ", q);
    show("; read 0 bytes = ", none);
    puts(still ? ", the packet is still there" : ", the packet is GONE");
    check(s == -EINVAL && big == -EMSGSIZE && reply == -EINVAL && p == -EFAULT && q == -EFAULT && none == 0 && still);
    close(fd);
}

static void talk(void) {
    int fd = ping_socket(GATEWAY, 1000);
    int n = ask(fd, 7, 'a', 32), ok = answered(fd, 7, 'a', 32);
    show("sock: 10.0.2.2: wrote ", n);
    puts(ok ? ", got the same bytes back" : ", got something else");
    n = ask(fd, 8, 'b', 1472);
    int big = answered(fd, 8, 'b', 1472);
    show("; the biggest one: ", n);
    puts(big ? ", back too" : ", NOT back");
    check(ok && big);

    /* 緩衝區比封包小：給得下多少就多少，剩下的不會留給下一次 read */
    ask(fd, 9, 'c', 32);
    int small = read(fd, (char *)in, 10), again;
    unsigned char kept = in[7];
    ask(fd, 10, 'd', 32);
    again = answered(fd, 10, 'd', 32);
    show("sock: read 10 of a 40-byte packet = ", small);
    puts(again ? ", the next read is the next packet" : ", the next read is NOT the next packet");
    check(small == 10 && kept == 9 && again);
    close(fd);

    /* 有沒有人回要看主機的網路，所以不等；送到閘道手上沒有，由 scripts/pcap-check.py 在線上看 */
    fd = ping_socket(FAR, 100);
    n = ask(fd, 1, 'f', 8);
    show("sock: 192.0.2.1 is not on this network: wrote ", n);
    puts(" (it goes to the gateway)");
    check(n == 16);
    close(fd);
}

static void several(void) {
    /* 序號一樣、內容不一樣，還故意反過來收：認的是 socket，不是序號 */
    int a = ping_socket(GATEWAY, 1000), b = ping_socket(GATEWAY, 1000);
    ask(a, 1, 'A', 16);
    ask(b, 1, 'B', 16);
    int ok = answered(b, 1, 'B', 16) & answered(a, 1, 'A', 16);
    puts(ok ? "sock: two sockets, the same address and number: each got its own" : "sock: two sockets got MIXED UP");
    check(ok);
    close(a);
    close(b);

    int kids[2], sum = 0;
    for (int k = 0; k < 2; k++) {
        kids[k] = fork();
        if (kids[k] == 0) {
            int fd = ping_socket(k ? DNS : GATEWAY, 1000), good = 0;
            for (int i = 1; i <= 20; i++) good += ask(fd, i, 'p' + k, 24) == 32 && answered(fd, i, 'p' + k, 24);
            exit(good);
        }
    }
    for (int k = 0; k < 2; k++) {
        int code = 0;
        wait(kids[k], &code);
        sum += code;
    }
    show("sock: two processes at once, 20 each: ", sum);
    puts(" answers");
    check(sum == 40);
}

static void on_signal(int sig) { (void)sig; }

/* 100 ms 之後有人對我們按 Ctrl+C */
static int poke(void) {
    int me = getpid(), pid = fork();
    if (pid == 0) {
        sleep(100);
        kill(me, SIGINT);
        exit(0);
    }
    return pid;
}

static void interrupted(void) {
    signal(SIGINT, on_signal);
    int fd = ping_socket(GATEWAY, 0);  /* 0：一直等 */
    int a = poke(), r = read(fd, (char *)in, sizeof in);
    wait(a, 0);
    connect(fd, IP4(10, 0, 2, 98), 0); /* 沒有這台機器：write 睡在 ARP 裡 */
    int b = poke(), w = ask(fd, 1, 'i', 8);
    wait(b, 0);
    show("sock: a signal while waiting: read = ", r);
    show(", write = ", w);
    check(r == -EINTR && w == -EINTR);
    close(fd);
    signal(SIGINT, SIG_DFL);
}

static void ourselves(void) {
    int fd = ping_socket(ME, 200);
    int n = ask(fd, 1, 'm', 32), ok = answered(fd, 1, 'm', 32);
    puts(ok && n == 40 ? "sock: 10.0.2.15 is us: we answered ourselves" : "sock: 10.0.2.15 is us, but NO answer");
    check(ok && n == 40);

    /* 佇列放 4 個；自己問自己，回應在 write 返回之前就到了，所以數得很準 */
    for (int i = 1; i <= 6; i++) ask(fd, i, 'q', 8);
    int got = 0;
    while (answered(fd, got + 1, 'q', 8)) got++;
    struct sysinfo t0, t1;
    sysinfo(&t0);
    int r = read(fd, (char *)in, sizeof in);
    sysinfo(&t1);
    show("sock: asked 6 times without reading: ", got);
    show(" kept, then read = ", r);
    puts(t1.ticks - t0.ticks >= 20 ? " after 200 ms" : " TOO EARLY");
    check(got == 4 && r == -ETIMEDOUT && t1.ticks - t0.ticks >= 20);

    ask(fd, 1, 'o', 8);                /* 換了對方，上一個人的回答就不要了 */
    connect(fd, GATEWAY, 0);
    r = read(fd, (char *)in, sizeof in);
    show("sock: connected to someone else, the old answer is gone: read = ", r);
    check(r == -ETIMEDOUT);
    connect(fd, ME, 0);

    /* fork 之後兩邊是同一扇門：子行程關掉自己那一份，父行程的還能用 */
    int pid = fork(), code = 0;
    if (pid == 0) {
        ask(fd, 1, 'k', 8);
        exit(close(fd));
    }
    wait(pid, &code);
    ok = answered(fd, 1, 'k', 8);
    puts(ok ? "sock: a child asked and left, the parent read the answer" : "sock: the parent did NOT get the answer");
    check(ok && code == 0);
    ask(fd, 1, 'z', 1000);             /* 不讀、不關就結束：kernel 要自己收拾（run_checked 會看記憶體）*/
    ask(ping_socket(GATEWAY, 0), 1, 'z', 1000);
}

/* Step 33：UDP。port 由 kernel 從 49152 起輪流配，49152 開機測試用掉了，所以這裡知道自己會拿到哪幾個
 *（只有開機那一次；在 shell 裡再跑一次的話這一段會錯）*/
static void datagrams(void) {
    int a = socket(SOCK_UDP, 200), b = socket(SOCK_UDP, 200), c = socket(SOCK_UDP, 200);
    int p0 = connect(a, ME, 0), p1 = connect(a, ME, 65536);
    int big = connect(a, ME, 49154) == 0 && connect(b, ME, 49153) == 0 && connect(c, ME, 49154) == 0 ? write(a, (char *)out, 1473) : 0;
    show("sock: UDP: port 0 = ", p0);
    show(", port 65536 = ", p1);
    show(", 1473 bytes = ", big);
    check(p0 == -EINVAL && p1 == -EINVAL && big == -EMSGSIZE);

    for (int i = 0; i < 1472; i++) out[i] = (unsigned char)(i * 7);
    int w[3] = { write(a, "hello", 5), write(a, "", 0), write(a, (char *)out, 1472) }, r[3], ok = 1;
    for (int i = 0; i < 3; i++) {
        r[i] = read(b, (char *)in, sizeof in);
        ok &= r[i] == w[i];
        if (i == 0) ok &= in[0] == 'h' && in[4] == 'o';
    }
    for (int i = 0; i < 1472; i++) ok &= in[i] == out[i];
    show("sock: UDP to ourselves: 3 packets, ", r[0]);
    show(", ", r[1]);
    show(" and ", r[2]);
    puts(ok ? " bytes, in order" : " bytes, NOT what we sent");
    check(ok && r[0] == 5 && r[1] == 0 && r[2] == 1472);

    /* Step 34：緩衝區給得很大、來的封包很小：只有放得到東西的那一頁才該配 */
    static struct sysinfo was, now;
    sbrk(-sbrk(0) & 4095);
    char *p = (char *)sbrk(1 << 20);
    write(a, "hello", 5);
    sysinfo(&was);
    int n = read(b, p, 1 << 20);
    sysinfo(&now);
    show("sock: UDP: read into a 1 MB buffer = ", n);
    show(", frames taken: ", (int)(was.free_frames - now.free_frames));
    check(n == 5 && was.free_frames - now.free_frames == 1);

    write(c, "psst", 4);               /* 到得了那個 port，但是 b 沒有在跟 c 說話 */
    int other = read(b, (char *)in, sizeof in);
    show("sock: UDP from a port we are not connected to: read = ", other);
    check(other == -ETIMEDOUT);
    close(a);
    close(b);
    close(c);
}

int main(void) {
    touch_all();                       /* Step 35：下面要數頁框 */
    wrong_use();
    talk();
    several();
    interrupted();
    ourselves();
    datagrams();
    return bad;
}
