/* =============================================================================
 * tcp.c — TCP 的規則（Step 44、45）
 * =============================================================================
 *  tcp        只跟自己說話，不靠外面：kernel 的開機測試跑它（run_checked，結束碼 0 = 全部正確）
 *  tcp out    跟主機上的 scripts/tcp-stub.py 說話：每個 port 一種脾氣（tests/tcp.keys）
 *  tcp data   也是跟它說話，送資料（tests/tcp-data.keys）
 *  tcp loss   中間的線會掉封包（scripts/bad-wire.py、tests/tcp-loss.keys）
 *  tcp dead   線斷了（QEMU monitor 的 set_link net0 off）：沒有人回答
 * ========================================================================== */
#include "ulib.h"

#define HOST    IP4(10, 0, 2, 2)
#define ME      IP4(10, 0, 2, 15)
#define LOST    IP4(10, 0, 2, 99)      /* 沒有這台機器 */
#define P_WAIT  10080                  /* scripts/tcp-stub.py：等我們先關 */
#define P_CLOSE 10081                  /* 接了馬上關 */
#define P_RESET 10082                  /* 接了，過一下丟 RST */
#define P_NONE  10083                  /* 沒有人在聽 */
#define P_BACK  10084                  /* 反過來連我們的 port 80 */
#define P_ECHO  10085                  /* 送什麼回什麼 */
#define P_SLOW  10086                  /* 先發呆 3 秒，再慢慢讀 */
#define P_SRC   10087                  /* 一連上就塞 100000 bytes 過來，送完就關 */
#define P_CHECK 10089                  /* 核對收到的，回答 ok 或哪裡不對 */
/* scripts/bad-wire.py：一個 port 一種壞法 */
#define P_NO_SYN    10090              /* 第一個 SYN 不見 */
#define P_NO_THIRD  10097              /* 我們的第 3 段不見 */
#define P_NO_OPEN   10098              /* 「視窗打開了」不見，直到我們去問 */
#define P_CUT       10099              /* 20 個封包之後再也不通 */
#define P_MESSY     10100              /* 丟、重複、晚到 */
#define LIST    32
#define BIG     100000

static char in[16];
static int bad;
static struct connent list[LIST];

static void show(const char *what, int v) {
    puts(what);
    putd(v);
}

static void check(int ok) {
    puts(ok ? "\n" : "  <-- WRONG\n");
    bad |= !ok;
}

static int same(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

/* 連到 port 的那一條現在是什麼狀態；沒有這一條回 "gone" */
static const char *state_of(int port) {
    int n = netstat(list, LIST);
    for (int i = 0; i < n; i++) {
        if (list[i].peer_port == (unsigned)port) return list[i].state;
    }
    return "gone";
}

/* 狀態要等對方的封包才會變：等它變成 want，最多 5 秒（FIN 掉了要重送）*/
static int becomes(int port, const char *want) {
    for (int i = 0; i < 500; i++) {
        if (same(state_of(port), want)) return 1;
        sleep(10);
    }
    return 0;
}

static void then(int port, const char *want) {
    int ok = becomes(port, want);
    puts(" -> ");
    puts(state_of(port));
    bad |= !ok;
}

/* 跟主機的連線有幾條。開機測試跟自己的那一條可能還在 TIME_WAIT，不算 */
static int count(const char *state) {
    int n = netstat(list, LIST), found = 0;
    for (int i = 0; i < n; i++) found += list[i].peer == HOST && (!state || same(list[i].state, state));
    return found;
}

/* 關了的連線都關完（只剩 TIME_WAIT）：在那之前它們還拿著兩個環，量記憶體會多出來。FIN 也會掉，可能要等好幾次重送 */
static int settled(void) {
    for (int i = 0; i < 1300; i++) {
        int n = netstat(list, LIST), open = 0;
        for (int k = 0; k < n; k++) open += !same(list[k].state, "TIME_WAIT");
        if (!open) return 1;
        sleep(100);
    }
    return 0;
}

static void on_signal(int sig) { (void)sig; }

static int poke(void) {                /* 100 ms 之後有人對我們按 Ctrl+C */
    int me = getpid(), pid = fork();
    if (pid == 0) {
        sleep(100);
        kill(me, SIGINT);
        exit(0);
    }
    return pid;
}

/* 第 i 個 byte 該是什麼：錯開一個封包、少一個 byte 都看得出來（scripts/tcp-stub.py 有一份一樣的）*/
static char pattern(unsigned i) { return (char)(i * 31 + (i >> 8) * 17 + (i >> 16)); }

static char data[20000];

static void fill(unsigned from, int n, int twist) {
    for (int i = 0; i < n; i++) data[i] = (char)(pattern(from + (unsigned)i) ^ twist);
}

/* 送出第 from 個起的 n 個，一次 piece 個。回傳送了幾個 */
static int send(int fd, unsigned from, int n, int piece, int twist) {
    int done = 0;
    while (done < n) {
        int want = n - done < piece ? n - done : piece;
        fill(from + (unsigned)done, want, twist);
        int w = write(fd, data, want);
        if (w > 0) done += w;
        if (w != want) break;
    }
    return done;
}

/* 收到檔尾或湊滿 n 個，一邊核對。回傳收了幾個；有一個不對就回 -1 */
static int receive(int fd, int n, int twist) {
    static char got[3000];             /* 和封包的大小故意不一樣 */
    int done = 0;
    while (done < n) {
        int want = n - done < (int)sizeof got ? n - done : (int)sizeof got, r = read(fd, got, want);
        if (r <= 0) break;
        for (int i = 0; i < r; i++) {
            if (got[i] != (char)(pattern((unsigned)(done + i)) ^ twist)) return -1;
        }
        done += r;
    }
    return done;
}

/* ---------------------------------------------------------------- 不靠外面 */

static void ourselves(void) {
    int fd = socket(SOCK_TCP, 0);
    int r = read(fd, in, 1), p0 = connect(fd, HOST, 0), none = connect(fd, ME, 9);
    show("tcp: before connect: read = ", r);
    show("; port 0 = ", p0);
    show("; nobody listens on our port 9: connect = ", none);
    check(r == -ENOTCONN && p0 == -EINVAL && none == -ECONNREFUSED);

    /* 還沒有 listen（Step 48），但是自己可以連到自己的 port：兩邊的 SYN 在路上交錯，兩邊其實是同一條。
     * 自己的 port 是 kernel 配的，從 49152 一個一個試，不對的都是「沒有人在聽」*/
    int port = 49152, e;
    while ((e = connect(fd, ME, port)) == -ECONNREFUSED) port++;
    int none_wanted = read(fd, in, 0), again = connect(fd, ME, port), other = connect(fd, HOST, P_WAIT);
    puts("tcp: connected to our own port: ");
    puts(state_of(port));
    show("; read 0 bytes = ", none_wanted);
    show(", connect again = ", again);
    show(", to someone else = ", other);
    check(e == 0 && same(state_of(port), "ESTABLISHED") && none_wanted == 0 && again == -EISCONN && other == -EISCONN);

    /* fork 之後兩邊是同一條：子行程關掉自己那一份，連線還在 */
    int pid = fork(), code = -1;
    if (pid == 0) exit(close(fd));
    wait(pid, &code);
    puts("tcp: a child closed its copy: ");
    puts(state_of(port));
    close(fd);
    puts("; we closed ours");
    then(port, "TIME_WAIT");
    check(code == 0);
}

/* 自己連自己的資料：寫進去的自己讀得到，和 pipe 一樣，只是多繞了一圈 TCP */
static void talk_to_ourselves(void) {
    int fd = socket(SOCK_TCP, 1000), port = 49152;
    while (connect(fd, ME, port) == -ECONNREFUSED) port++;
    int w = send(fd, 0, 6000, 6000, 0), r = receive(fd, 6000, 0), bad_w = write(fd, (char *)0x100000, 10), bad_r = read(fd, (char *)0x100000, 10);
    show("tcp: to ourselves: wrote ", w);
    show(", read ", r);
    show("; kernel pointer: write = ", bad_w);
    show(", read = ", bad_r);
    check(w == 6000 && r == 6000 && bad_w == -EFAULT && bad_r == -EFAULT);

    int pid = fork(), code = -1;       /* 比環大很多：寫的人一定要等讀的人 */
    if (pid == 0) exit(send(fd, 0, 50000, 7777, 0) != 50000);
    r = receive(fd, 50000, 0);
    wait(pid, &code);
    show("tcp: a child wrote 50000, we read ", r);
    write(fd, "left", 4);              /* 沒有讀完就關：直接切斷，不留 TIME_WAIT */
    sleep(20);
    close(fd);
    puts("; closed with 4 bytes unread: ");
    puts(state_of(port));
    check(code == 0 && r == 50000 && same(state_of(port), "gone"));
}

/* ---------------------------------------------------------------- scripts/tcp-stub.py */

static int call(unsigned ip, int port, int timeout, int *e) {
    int fd = socket(SOCK_TCP, timeout);
    *e = connect(fd, ip, port);
    return fd;
}

static void outside(void) {
    int e, fd = call(HOST, P_NONE, 0, &e), lost;
    int fd2 = call(LOST, P_WAIT, 0, &lost);
    show("tcp: nobody listens on 10.0.2.2:10083: connect = ", e);
    show("; no such machine as 10.0.2.99: ", lost);
    check(e == -ECONNREFUSED && lost == -EHOSTUNREACH && count(0) == 0);
    close(fd);
    close(fd2);

    fd = call(HOST, P_WAIT, 200, &e);
    struct sysinfo t0, t1;
    sysinfo(&t0);
    int r = read(fd, in, 1);
    sysinfo(&t1);
    signal(SIGINT, on_signal);
    int fd3 = call(HOST, P_WAIT, 0, &lost), pid = poke(), i = read(fd3, in, 1);
    wait(pid, 0);
    signal(SIGINT, SIG_DFL);
    show("tcp: they say nothing: read = ", r);
    puts(t1.ticks - t0.ticks >= 20 ? " after 200 ms" : " TOO EARLY");
    show(", a signal = ", i);
    check(r == -ETIMEDOUT && t1.ticks - t0.ticks >= 20 && i == -EINTR);
    close(fd3);
    close(fd);

    fd = call(HOST, P_WAIT, 0, &e);
    show("tcp: we close first:   connect = ", e);
    close(fd);
    for (int k = 0; k < 100 && count("TIME_WAIT") < 3; k++) sleep(10);
    show("; connections in TIME_WAIT: ", count("TIME_WAIT"));
    check(e == 0 && count("TIME_WAIT") == 3 && count(0) == 3);

    fd = call(HOST, P_CLOSE, 0, &e);
    show("tcp: they close first: connect = ", e);
    show(", read = ", r = read(fd, in, 1));
    then(P_CLOSE, "CLOSE_WAIT");
    puts("; then we close");
    close(fd);
    then(P_CLOSE, "gone");
    check(e == 0 && r == 0);

    fd = call(HOST, P_RESET, 0, &e);
    show("tcp: they reset:       connect = ", e);
    show(", read = ", r = read(fd, in, 1));
    then(P_RESET, "gone");
    check(e == 0 && r == -ECONNRESET);
    close(fd);

    fd = call(HOST, P_BACK, 0, &e);    /* 它接了之後連我們的 port 80：沒有人在聽，kernel 回 RST（pcap-check 看線上、tcp-stub.log 看它拿到什麼）*/
    r = read(fd, in, 1);
    close(fd);
    show("tcp: they called us back on port 80: read = ", r);
    check(e == 0 && r == 0);

    int good = 0;
    for (int k = 0; k < 100; k++) {
        fd = call(HOST, P_CLOSE, 0, &e);
        good += e == 0 && read(fd, in, 1) == 0;
        close(fd);
    }
    becomes(P_CLOSE, "gone");
    show("tcp: 100 times, they close first: ", good);
    show(" good; connections left: ", count(0) - count("TIME_WAIT"));
    check(good == 100 && count(0) == count("TIME_WAIT") && count(0) == 3);

    /* 每一次都留下一個 TIME_WAIT：表只有 16 格，最老的要讓位 */
    good = 0;
    for (int k = 0; k < 100; k++) {
        fd = call(HOST, P_WAIT, 0, &e);
        good += e == 0;
        close(fd);
    }
    for (int k = 0; k < 100 && count("TIME_WAIT") < 16; k++) sleep(10);
    show("tcp: 100 times, we close first: ", good);
    show(" good; connections left: ", count(0));
    show(", in TIME_WAIT: ", count("TIME_WAIT"));
    check(good == 100 && count(0) == 16 && count("TIME_WAIT") == 16);
}

static int ask(int port, int n, int piece) {       /* 送 n 個給 port，回傳它說的是不是 ok */
    int e, fd = call(HOST, port, 0, &e);
    char head[4] = { (char)n, (char)(n >> 8), (char)(n >> 16), (char)(n >> 24) }, answer[40];
    int w = write(fd, head, 4), r = 0, k;
    w += send(fd, 0, n, piece, 0);
    while (r < (int)sizeof answer - 1 && (k = read(fd, answer + r, (int)sizeof answer - 1 - r)) > 0) r += k;
    answer[r] = 0;
    close(fd);
    if (e || w != n + 4 || !same(answer, "ok\n")) {
        show("[wrote ", w);
        puts(", they say: ");
        puts(r ? answer : "nothing\n");
        return 0;
    }
    return 1;
}

static int echo_at(int port, int twist) {          /* 一邊寫一邊讀：都等著寫的話，兩邊都塞滿就動不了了 */
    int e, fd = call(HOST, port, 0, &e), pid = fork(), code = -1;
    if (pid == 0) exit(send(fd, 0, BIG, 5000, twist) != BIG);
    int r = receive(fd, BIG, twist);
    wait(pid, &code);
    close(fd);
    return e == 0 && code == 0 ? r : -2;
}

static int echo(int twist) { return echo_at(P_ECHO, twist); }

static void stream(void) {
    struct sysinfo t0, t1;
    int e, n = echo(0);
    show("tcp: 100000 bytes there and back: ", n);
    check(n == BIG);

    int one = ask(P_CHECK, 3000, 1), big = ask(P_CHECK, 20000, 20000), odd = ask(P_CHECK, 30000, 1461);
    puts(one ? "tcp: 1 byte at a time: ok" : "tcp: 1 byte at a time: WRONG");
    puts(big ? ", 20000 at once: ok" : ", 20000 at once: WRONG");
    puts(odd ? ", 1461 at a time: ok" : ", 1461 at a time: WRONG");
    check(one && big && odd);

    sysinfo(&t0);
    int slow = ask(P_SLOW, 6000000, 20000);
    sysinfo(&t1);
    puts(slow ? "tcp: they read slowly: ok" : "tcp: they read slowly: WRONG");
    puts(t1.ticks - t0.ticks >= 300 ? ", we waited for them" : ", and we did NOT wait");
    check(slow && t1.ticks - t0.ticks >= 300);

    int fd = call(HOST, P_SRC, 0, &e);
    sleep(1500);                       /* 我們不讀：視窗到 0，對方要停下來等（pcap-check 看線上）*/
    n = receive(fd, 2 * BIG, 0);
    int end = read(fd, in, 1);
    puts("tcp: we read late: ");
    putd(n);
    show(", then the end: ", end);
    puts(", ");
    puts(state_of(P_SRC));
    check(n == BIG && end == 0 && same(state_of(P_SRC), "CLOSE_WAIT"));
    close(fd);

    int kids[2], sum = 0;
    for (int k = 0; k < 2; k++) {
        kids[k] = fork();
        if (kids[k] == 0) exit(echo(k + 1) == BIG);
    }
    for (int k = 0; k < 2; k++) {
        int code = 0;
        wait(kids[k], &code);
        sum += code;
    }
    show("tcp: two connections at once, different bytes: ", sum);
    puts(" of 2 right");
    check(sum == 2);

    /* 對方切斷之後再寫：預設是結束，和沒有人讀的 pipe 一樣 */
    fd = call(HOST, P_RESET, 0, &e);
    int r = read(fd, in, 1), pid = fork(), code = 0;
    if (pid == 0) {
        write(fd, "x", 1);
        exit(0);
    }
    wait(pid, &code);
    signal(SIGPIPE, SIG_IGN);
    int w = write(fd, "x", 1);
    signal(SIGPIPE, SIG_DFL);
    show("tcp: they reset: read = ", r);
    show(", a child wrote: exit code ", code);
    show(", SIGPIPE ignored: write = ", w);
    check(r == -ECONNRESET && code == 128 + SIGPIPE && w == -EPIPE);
    close(fd);

    /* 緩衝區給 64 KB、來了 2000 個：只有放得到東西的頁才配（Step 34）*/
    fd = call(HOST, P_ECHO, 0, &e);
    sbrk(-sbrk(0) & 4095);
    char *p = (char *)sbrk(65536);
    static struct sysinfo was, now;
    send(fd, 0, 2000, 2000, 0);
    sleep(300);
    sysinfo(&was);
    n = read(fd, p, 65536);
    sysinfo(&now);
    show("tcp: read into a 64 KB buffer = ", n);
    show(", frames taken: ", (int)(was.free_frames - now.free_frames));
    check(n == 2000 && was.free_frames - now.free_frames == 1);
    close(fd);
}

static int since(const struct sysinfo *t0) {      /* 過了幾毫秒 */
    struct sysinfo t;
    sysinfo(&t);
    return (int)((t.ticks - t0->ticks) * 1000 / t.hz);
}

static void lossy(void) {
    static const char *const what[] = { "the first SYN", "the first SYN+ACK", "our first FIN", "their first FIN", "the ACK of their FIN",
                                        "our first data", "their first data", "our third packet" };
    struct sysinfo t0, t1;
    int e, code, cut[2], cutter;
    pipe(cut);
    sysinfo(&t1);
    if ((cutter = fork()) == 0) {      /* 線斷掉的這一條要等一分鐘才放棄：另外跑 */
        int fd = call(HOST, P_CUT, 0, &e), w;
        signal(SIGPIPE, SIG_IGN);
        do w = write(fd, data, 5000); while (w > 0);
        int r[3] = { w, read(fd, in, 1), since(&t1) / 1000 };
        write(cut[1], (char *)r, sizeof r);
        exit(0);
    }
    for (int i = 0; i < 8; i++) {
        int port = P_NO_SYN + i;
        sysinfo(&t0);
        int fast = port == P_NO_THIRD, n = fast ? 20000 : 7000;     /* 後面要還有夠多的封包，才會有三個一樣的 ACK */
        int fd = call(HOST, port, 0, &e), w = send(fd, 0, n, n, 0), r = receive(fd, n, 0), ms = since(&t0);
        close(fd);
        int ok = e == 0 && w == n && r == n && becomes(port, "TIME_WAIT");
        puts("tcp: lost ");
        puts(what[i]);
        show(": there and back: ", r);
        puts(ok ? ", closed" : ", WRONG");
        puts(fast && ms < 900 ? ", and we did not have to wait a second" : "");
        check(ok && (!fast || ms < 900));
    }
    sysinfo(&t0);
    int ok = ask(P_NO_OPEN, 3200000, 20000);
    puts("tcp: their window opened and nobody told us: ");
    puts(ok ? "we asked" : "WRONG");
    check(ok);
    for (int i = 0; i < 2; i++) {
        int n = echo_at(P_MESSY, i);
        show("tcp: lost, doubled and late: there and back: ", n);
        check(n == BIG);
    }

    /* 自己連自己，一次寫 1 個：送給自己的佇列只放得下 32 個，多的就掉了 */
    int port = 49152, fd = socket(SOCK_TCP, 0);
    while (connect(fd, ME, port) == -ECONNREFUSED) port++;
    int w = send(fd, 0, 2000, 1, 0), r = receive(fd, 2000, 0);
    close(fd);
    show("tcp: to ourselves, 1 byte at a time: ", r);
    check(w == 2000 && r == 2000);

    int got[3] = { 0, 0, 0 };
    read(cut[0], (char *)got, sizeof got);
    wait(cutter, &code);
    show("tcp: the wire died: write = ", got[0]);
    show(", read = ", got[1]);
    puts(got[2] >= 62 && got[2] <= 70 ? ", after about a minute" : ", at the WRONG time");
    check(got[0] == -ETIMEDOUT && got[1] == -ETIMEDOUT && got[2] >= 62 && got[2] <= 70);
    close(cut[0]);
    close(cut[1]);
    if (!settled()) {
        puts("tcp: something never closed");
        check(0);
    }
}

static void dead(void) {
    struct sysinfo t0, t1;
    int e, was = count(0);
    sysinfo(&t0);
    int fd = call(HOST, P_WAIT, 0, &e);
    sysinfo(&t1);
    int s = (int)((t1.ticks - t0.ticks) / t1.hz);
    show("tcp: the wire is cut: connect = ", e);
    puts(s >= 14 && s <= 17 ? " after about 15 seconds" : " at the WRONG time");
    signal(SIGINT, on_signal);
    int pid = poke(), r = connect(fd, HOST, P_WAIT);
    wait(pid, 0);
    show("; a signal while waiting = ", r);
    check(e == -ETIMEDOUT && s >= 14 && s <= 17 && r == -EINTR && count(0) <= was && count(0) == count("TIME_WAIT"));   /* 表滿的時候，這兩條會各趕走一個 TIME_WAIT */
    close(fd);
}

/* ---------------------------------------------------------------- 等人來連（Step 48）。都在這台機器裡面 */

#define DOOR 8099

static int guest(int wait_ms, int n) {             /* 另一個行程：連 DOOR，送 n 個，收回一樣多個。結束碼 0 = 都對 */
    int pid = fork();
    if (pid == 0) {
        for (int i = 3; i < 8; i++) close(i);      /* fork 也把門抄了一份：不關的話，那一邊關了也還有人在聽 */
        sleep(wait_ms);
        int fd = socket(SOCK_TCP, 0), e = connect(fd, ME, DOOR);
        exit(e ? 1 : n == 0 ? read(fd, in, 1) != -ECONNRESET : send(fd, 0, n, 700, 0) != n || receive(fd, n, 1) != n);
    }
    return pid;
}

static int host_one(int door, int n) {             /* 領一個，收 n 個，送回去 */
    int fd = accept(door), r = fd < 0 ? fd : receive(fd, n, 0);
    if (r == n) r = send(fd, 0, n, 700, 1);
    if (fd >= 0) close(fd);
    return r;
}

static void serve(void) {
    int door = socket(SOCK_TCP, 0), other = socket(SOCK_TCP, 0), udp = socket(SOCK_UDP, 0), code = -1, code2 = -1;
    show("tcp: bind to port 0 = ", bind(door, 0));
    int e1 = bind(door, 65536), e2 = bind(udp, DOOR), e3 = bind(1, DOOR), e4 = bind(7, DOOR), e5 = listen(door, 1), e6 = accept(door);
    show(", 65536 = ", e1);
    show(", UDP = ", e2);
    show(", not a socket = ", e3);
    show(", not open = ", e4);
    show("; listen before bind = ", e5);
    show(", accept before listen = ", e6);
    check(e1 == -EINVAL && e2 == -EINVAL && e3 == -ENOTSOCK && e4 == -EBADF && e5 == -EINVAL && e6 == -EINVAL);

    int b = bind(door, DOOR), b2 = bind(other, DOOR), b3 = bind(door, DOOR + 1), c = connect(door, HOST, P_WAIT), l = listen(door, 1), l2 = listen(door, 1);
    int r = read(door, in, 1), w = write(door, "x", 1);
    show("tcp: bind = ", b);
    show(", somebody else on the same port = ", b2);
    show(", twice = ", b3);
    show(", connect = ", c);
    show("; listen = ", l);
    show(", twice = ", l2);
    show("; read = ", r);
    show(", write = ", w);
    check(b == 0 && b2 == -EADDRINUSE && b3 == -EINVAL && c == -EINVAL && l == 0 && l2 == -EINVAL && r == -ENOTCONN && w == -ENOTCONN);

    int pid = guest(50, 20000), n = host_one(door, 20000);
    wait(pid, &code);
    show("tcp: one guest, there and back: ", n);
    check(n == 20000 && code == 0);

    /* 佇列只有 1 格，先不領：第二個人的 SYN 沒有人理，他過一秒再送一次就排得進去 */
    pid = guest(0, 300);
    int pid2 = guest(20, 300);
    sleep(300);
    n = host_one(door, 300);
    int n2 = host_one(door, 300);
    wait(pid, &code);
    wait(pid2, &code2);
    show("tcp: two guests, room for one in the queue: ", n);
    show(" and ", n2);
    check(n == 300 && n2 == 300 && code == 0 && code2 == 0);

    /* 兩個行程一起等在同一個門口：一人領一個 */
    pid = fork();
    if (pid == 0) exit(host_one(door, 500) != 500);
    int g = guest(50, 500), g2 = guest(1200, 500), gc = -1, gc2 = -1;
    n = host_one(door, 500);
    wait(pid, &code);
    wait(g, &gc);
    wait(g2, &gc2);
    show("tcp: two of us at the door: ", n);
    show(", the other one: ", code);
    check(n == 500 && code == 0 && gc == 0 && gc2 == 0);

    signal(SIGINT, on_signal);
    pid = poke();
    n = accept(door);
    wait(pid, 0);
    signal(SIGINT, SIG_DFL);
    show("tcp: a signal while we wait for a guest: ", n);
    check(n == -EINTR);

    /* 有人在排隊，我們不做了：他看到連線被切斷。剛剛的連線還在 TIME_WAIT，同一個 port 馬上可以再用 */
    pid = guest(0, 0);
    sleep(300);
    close(door);
    wait(pid, &code);
    b2 = bind(other, DOOR);
    l = listen(other, 5);
    pid = guest(0, 300);
    n = host_one(other, 300);
    wait(pid, &code2);
    show("tcp: we leave while somebody waits: he sees a reset: ", code == 0);
    show("; the same port again at once: ", b2);
    show(", ", n);
    check(code == 0 && b2 == 0 && l == 0 && n == 300 && code2 == 0);
    close(other);
    close(udp);
}

int main(int argc, char **argv) {
    touch_all();
    if (argc == 1) {
        ourselves();
        talk_to_ourselves();
    }
    else if (same(argv[1], "out")) outside();
    else if (same(argv[1], "data")) stream();
    else if (same(argv[1], "loss")) lossy();
    else if (same(argv[1], "dead")) dead();
    else if (same(argv[1], "serve")) serve();
    else if (same(argv[1], "settle")) bad |= !settled();      /* 等連線都關完：tests/httpd-loss.keys */
    else {
        eputs("usage: tcp, tcp out, tcp data, tcp loss, tcp dead, tcp serve or tcp settle\n");
        return 1;
    }
    if (argc > 1) puts(bad ? "tcp: something is WRONG\n" : "tcp: all of it as it should be\n");
    return bad;
}
