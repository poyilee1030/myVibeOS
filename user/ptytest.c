/* =============================================================================
 * ptytest.c — PTYTEST.ELF：pty 的規則（Step 56）。結束碼 0 = 全部和預期一樣
 * ========================================================================== */
#include "ulib.h"

static int wrong;

static void say(const char *what, int ok) {
    puts("pty: ");
    puts(what);
    puts(ok ? "\n" : ": WRONG\n");
    wrong |= !ok;
}

static int same(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0;
    return 1;
}

/* 一個自己一組、當這個終端機前景的子行程，fd 0 是 slave。how：1 = 空轉，2 = 一直等人打字 */
static int child(int master, int slave, int how) {
    int pid = fork();
    if (pid == 0) {
        dup2(slave, 0);
        close(slave);
        close(master);
        setpgid(0, 0);
        int e = tcsetpgrp(getpid());
        write(0, e == 0 ? "ready" : "ERROR", 5);
        char c;
        while (how == 1) { }
        while (read(0, &c, 1) > 0) { }
        exit(3);
    }
    char buf[8];
    read(master, buf, 5);                          /* 等它當上前景 */
    return pid;
}

static int ended(int pid) {
    int code = -1;
    wait(pid, &code);
    return code;
}

/* 還在跑嗎：ps 裡有、而且不是只剩結束碼 */
static int alive(int pid) {
    static struct psent list[64];
    int n = ps(list, 64);
    for (int i = 0; i < n; i++) if ((int)list[i].pid == pid) return !same(list[i].state, "zombie", 6);
    return 0;
}

/* 0.1 秒之後有人從 to 寫一個字：在 from 這一頭 poll 的人要馬上醒。沒有人叫的話，會睡滿一秒才看到 */
static int woken(int from, int to, int leave) {     /* leave：不寫，結束就好，它手上的 to 是最後一個 */
    struct sysinfo was, now;
    struct pollent p = { from, POLL_IN, 0 };
    char c;
    int pid = fork();
    if (pid == 0) {
        sleep(100);
        if (!leave) write(to, "\n", 1);
        exit(0);
    }
    if (leave) close(to);
    sysinfo(&was);
    int n = poll(&p, 1, 1000);
    sysinfo(&now);
    wait(pid, 0);
    return n == 1 && now.ticks - was.ticks < 90 && read(from, &c, 1) == !leave;
}

int main(int argc, char **argv) {
    (void)argv;
    if (argc > 1) {                                /* ptytest crash：給終端機的測試用。停在反白的中間（Step 57）*/
        puts("\033[7m");
        *(volatile int *)16 = 1;
    }
    int p[2], q[2];
    char buf[3000];
    pty(p);
    write(p[0], "ls\npwd\n", 7);
    int n1 = read(p[1], buf, 100), line = same(buf, "ls\n", 3), n2 = read(p[1], buf + 10, 100);
    say("typed two lines: one read gets one line", n1 == 3 && line && n2 == 4 && same(buf + 10, "pwd\n", 4));
    write(p[1], "hello\nworld\n", 12);
    say("printed two lines: one read gets everything", read(p[0], buf, 100) == 12 && same(buf, "hello\nworld\n", 12));

    for (int i = 0; i < 3000; i++) buf[i] = (char)('a' + i % 26);
    int kept = write(p[0], buf, 300), more = write(p[0], buf, 10);   /* 沒有人讀：不能睡，不然終端機就卡住了 */
    say("typing when nobody reads never blocks: 256 kept, then 0", kept == 256 && more == 0);
    write(p[0], "\003", 1);
    struct pollent look = { p[1], POLL_IN, 0 };
    say("Ctrl+C throws away what was typed before it", poll(&look, 1, 0) == 0);

    int pid = fork();
    if (pid == 0) exit(write(p[1], buf, 3000) == 3000 ? 0 : 1);      /* 比環大：要等終端機讀 */
    int got = 0, good = 1;
    while (got < 3000) {
        char part[700];
        int n = read(p[0], part, sizeof part);
        for (int i = 0; i < n; i++) good &= part[i] == (char)('a' + (got + i) % 26);
        got += n;
    }
    say("printing more than fits waits for the terminal", ended(pid) == 0 && good && got == 3000);

    say("poll wakes up on both sides", woken(p[0], p[1], 0) && woken(p[1], p[0], 0));

    pty(q);
    int a = child(p[0], p[1], 1), b = child(q[0], q[1], 1);
    write(p[0], "\003", 1);
    int first = ended(a);
    sleep(50);
    int still = alive(b) && !alive(a);
    write(q[0], "\003", 1);
    say("Ctrl+C stops the foreground of its own terminal only", first == 128 + SIGINT && still && ended(b) == 128 + SIGINT);

    a = child(p[0], p[1], 1);                      /* 不讀不寫的 */
    b = child(p[0], p[1], 2);                      /* 等人打字的。a 現在是背景 */
    close(p[1]);
    close(p[0]);
    int ca = ended(a), cb = ended(b);
    say("the terminal is closed: everyone in it gets signal 1", ca == 128 + SIGHUP && cb == 128 + SIGHUP);

    int gone = woken(q[0], q[1], 1);
    int end = read(q[0], buf, 10), none = write(q[0], "x", 1);
    close(q[0]);
    say("the program is gone: end of file, and typing says -32", gone && end == 0 && none == -EPIPE);

    pty(p);
    signal(SIGHUP, SIG_IGN);
    close(p[0]);
    signal(SIGPIPE, SIG_IGN);
    int e1 = read(p[1], buf, 10), e2 = write(p[1], "x", 1);
    close(p[1]);
    say("the terminal is gone: end of file, and printing says -32", e1 == 0 && e2 == -EPIPE);
    say("a bad pointer: -14", pty((int *)16) == -EFAULT);
    puts(wrong ? "pty: FAILED\n" : "pty: all as expected\n");
    return wrong;
}
