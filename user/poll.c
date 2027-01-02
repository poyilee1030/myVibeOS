/* =============================================================================
 * poll.c — POLL.ELF：共用記憶體與同時等好幾個 fd（Step 55）
 * =============================================================================
 *  結束碼 0 = 全部和預期一樣。「poll other 大小」是給自己 exec 的那一半：另一個程式，從 fd 5 看到同一塊
 * ========================================================================== */
#include "ulib.h"

static int wrong;

static void say(const char *what, int ok) {
    puts("poll: ");
    puts(what);
    puts(ok ? "\n" : ": WRONG\n");
    wrong |= !ok;
}

static int now(void) {
    struct sysinfo i;
    sysinfo(&i);
    return (int)i.ticks;
}

/* 只等一個 fd；回它好了什麼。沒有人叫醒的話，時間到的時候還會再看一次、回 1：所以也要看等了多久，差不多用光了算錯 */
static int one(int fd, int want, int ms) {
    struct pollent p = { fd, (short)want, 99 };
    int from = now(), n = poll(&p, 1, ms), ticks = now() - from;
    if (n > 0 && ms >= 1000 && ticks >= ms / 10 * 9 / 10) return 98;
    return n < 0 ? n : n == (p.ready != 0) ? p.ready : 99;
}

/* 另一個程式：fd 5 是那一塊。看到 exec 之前寫的，再寫一個回去 */
static int other(int size) {
    volatile int *m = (volatile int *)mmap(5, size, MAP_SHARED);
    if ((int)m < 0 || m[0] != 1234 || m[size / 4 - 1] != 5678) return 1;
    m[1] = 4321;
    return 0;
}

static int free_pages(void) {
    struct sysinfo i;
    sysinfo(&i);
    return (int)i.free_frames;
}

static void test_shm(void) {
    int size = 300 * 1000, code = -1;              /* 不是一頁的倍數 */
    int fd = shm(size);
    volatile int *m = (volatile int *)mmap(fd, size, MAP_SHARED);
    int zero = 1;
    for (int i = 0; i < size / 4; i++) zero &= m[i] == 0;
    m[0] = 1234;
    m[size / 4 - 1] = 5678;
    int pid = fork();
    if (pid == 0) {
        dup2(fd, 5);
        char *args[] = { "poll", "other", "300000", 0 };
        execv("POLL.ELF", args);
        exit(9);
    }
    wait(pid, &code);
    say("another program, after exec, sees the same memory and writes back", fd >= 0 && zero && code == 0 && m[1] == 4321);

    close(fd);                                     /* 映射還在，所以那一塊還在 */
    int kept = m[0] == 1234;
    pid = fork();
    if (pid == 0) {
        m[2] = 99;
        exit(0);
    }
    wait(pid, &code);
    kept &= m[2] == 99;
    munmap((int)m);
    int before = free_pages();                     /* page table 與自己碰過的頁都配好了，再來一輪不應該再少 */
    fd = shm(size);
    m = (volatile int *)mmap(fd, size, MAP_SHARED);
    close(fd);
    kept &= free_pages() == before - (size + 4095) / 4096;
    munmap((int)m);
    say("it lives until the last fd and the last mapping are gone", kept && free_pages() == before);

    fd = shm(5000);
    int e1 = shm(0), e2 = shm(0x7000000), e3 = mmap(fd, 5000, 0), e4 = mmap(fd, 5001, MAP_SHARED), e5 = write(fd, "x", 1);
    char c;
    int e6 = read(fd, &c, 1);
    close(fd);
    say("nothing, 112 MB, private, too long, write, read: all -22", e1 == -EINVAL && e2 == -EINVAL && e3 == -EINVAL && e4 == -EINVAL && e5 == -EINVAL && e6 == -EINVAL);
}

static void test_poll(void) {
    int a[2], b[2], code;
    pipe(a);
    pipe(b);
    unsigned t0 = now_ms();
    int none = one(a[0], POLL_IN, 0), late = one(a[0], POLL_IN, 200);
    unsigned took = now_ms() - t0;
    say("nobody came: 0 at once, 0 after 200 ms", none == 0 && late == 0 && took >= 190 && took < 2000);

    int pid = fork();
    if (pid == 0) {
        sleep(100);
        write(b[1], "x", 1);
        exit(0);
    }
    struct pollent p[3] = { { a[0], POLL_IN, 0 }, { b[0], POLL_IN, 0 }, { 31, POLL_IN, 0 } };
    int n = poll(p, 2, -1);                        /* 兩條都空的，等到第二條有東西 */
    say("two pipes, no limit: woken by the second one", n == 1 && p[0].ready == 0 && p[1].ready == POLL_IN);
    wait(pid, &code);
    n = poll(p, 3, -1);
    say("a fd that is not open is told at once", n == 2 && p[2].ready == POLL_BAD);

    char buf[512];
    int room = one(a[1], POLL_OUT, 0);
    write(a[1], buf, 512 - 60);                    /* 剩 60 格：不到 POLL_ROOM */
    int full = one(a[1], POLL_OUT, 0);
    pid = fork();
    if (pid == 0) {
        sleep(100);
        read(a[0], buf, 100);
        exit(0);
    }
    int again = one(a[1], POLL_OUT, 5000);
    wait(pid, &code);
    say("room to write: yes, no when full, yes after someone reads", room == POLL_OUT && full == 0 && again == POLL_OUT);

    while (one(a[0], POLL_IN, 0)) read(a[0], buf, sizeof buf);
    pid = fork();
    if (pid == 0) {
        close(a[0]);
        sleep(100);
        exit(0);                                   /* 寫端跟著關掉：沒有人會再寫了 */
    }
    close(a[1]);
    int end = one(a[0], POLL_IN, 5000), got = read(a[0], buf, 1);
    wait(pid, &code);
    say("the writer left: ready, and read says end of file", end == POLL_IN && got == 0);
    close(b[0]);
    say("the reader left: ready, so the writer finds out", one(b[1], POLL_OUT, 0) == POLL_OUT);

    say("a disk file is always ready; the keyboard is not", one(open("NOTES.TXT"), POLL_IN | POLL_OUT, 0) == (POLL_IN | POLL_OUT) && one(0, POLL_IN, 0) == 0);
    say("65 at a time: -22; a bad pointer: -14", poll(p, 65, 0) == -EINVAL && poll((struct pollent *)16, 1, 0) == -EFAULT);
}

static volatile int rang;
static void ring(int sig) { rang = sig; }

/* 一個寫、一個 poll：寫的那一下剛好落在「看完清單」與「睡著」之間的話，叫醒會不會落空。兩顆 CPU 才撞得到，那條縫又很短：
   清單放 64 格，只有第一格會有東西，看過它之後還要看 63 格才睡。用共用記憶體對時間，寫的人每一次晚一點點 */
static void test_race(void) {
    enum { ROUNDS = 3000 };
    int p[2], quiet[2], code, lost = 0;
    char c = 0;
    struct pollent list[POLL_MAX];
    volatile int *go = (volatile int *)mmap(-1, 4096, MAP_SHARED);
    pipe(p);
    pipe(quiet);
    for (int i = 0; i < POLL_MAX; i++) list[i] = (struct pollent){ i ? quiet[0] : p[0], POLL_IN, 0 };
    int pid = fork();
    if (pid == 0) {
        for (int i = 0; i < ROUNDS; i++) {
            for (int n = 0; *go != i + 1; n++) {
                if (n > 2000) yield();             /* 只有一顆 CPU 的話，要讓它跑 */
            }
            for (volatile int spin = i % 1000; spin > 0; spin--) { }
            write(p[1], &c, 1);
        }
        exit(0);
    }
    int met = 0;
    while (met < ROUNDS && lost < 5) {             /* 壞了的話，每一次都要等一秒：五次就夠了 */
        int from = now();
        *go = ++met;
        lost += poll(list, POLL_MAX, 1000) != 1 || now() - from >= 90;   /* 落空了還是會回 1：時間到的時候會再看一次。要看等了多久 */
        read(p[0], &c, 1);
    }
    if (met < ROUNDS) kill(pid, SIGKILL);
    wait(pid, &code);
    munmap((int)go);
    puts("poll: ");
    putd(met);
    puts(" times the writer and the waiter met, lost ");
    putd(lost);
    puts("\n");
    wrong |= lost;
}

static void test_signal(void) {
    int p[2], me = getpid(), code;
    pipe(p);
    signal(SIGTERM, ring);
    int pid = fork();
    if (pid == 0) {
        sleep(100);
        kill(me, SIGTERM);
        exit(0);
    }
    int r = one(p[0], POLL_IN, -1);
    wait(pid, &code);
    say("a signal interrupts it: -4", r == -EINTR && rang == SIGTERM);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        (void)argv;
        return other(300000);
    }
    test_shm();
    test_poll();
    test_signal();
    test_race();
    puts(wrong ? "poll: FAILED\n" : "poll: all as expected\n");
    return wrong;
}
