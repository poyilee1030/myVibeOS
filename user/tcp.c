/* =============================================================================
 * tcp.c — TCP 的規則（Step 44）
 * =============================================================================
 *  tcp        只跟自己說話，不靠外面：kernel 的開機測試跑它（run_checked，結束碼 0 = 全部正確）
 *  tcp out    跟主機上的 scripts/tcp-stub.py 說話：每個 port 一種脾氣（tests/tcp.keys）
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
#define LIST    32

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

/* 狀態要等對方的封包才會變：等它變成 want，最多一秒 */
static int becomes(int port, const char *want) {
    for (int i = 0; i < 100; i++) {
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

static void dead(void) {
    struct sysinfo t0, t1;
    int e, was = count(0);
    sysinfo(&t0);
    int fd = call(HOST, P_WAIT, 0, &e);
    sysinfo(&t1);
    int s = (int)((t1.ticks - t0.ticks) / t1.hz);
    show("tcp: the wire is cut: connect = ", e);
    puts(s >= 9 && s <= 12 ? " after about 10 seconds" : " at the WRONG time");
    signal(SIGINT, on_signal);
    int pid = poke(), r = connect(fd, HOST, P_WAIT);
    wait(pid, 0);
    show("; a signal while waiting = ", r);
    check(e == -ETIMEDOUT && s >= 9 && s <= 12 && r == -EINTR && count(0) <= was && count(0) == count("TIME_WAIT"));   /* 表滿的時候，這兩條會各趕走一個 TIME_WAIT */
    close(fd);
}

int main(int argc, char **argv) {
    touch_all();
    if (argc == 1) ourselves();
    else if (same(argv[1], "out")) outside();
    else if (same(argv[1], "dead")) dead();
    else {
        eputs("usage: tcp, tcp out or tcp dead\n");
        return 1;
    }
    if (argc > 1) puts(bad ? "tcp: something is WRONG\n" : "tcp: all of it as it should be\n");
    return bad;
}
