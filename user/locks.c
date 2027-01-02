/* =============================================================================
 * locks.c — LOCKS.ELF：futex、mutex、條件變數、semaphore，一項一項試（Step 51）
 * ========================================================================== */
#include "ulib.h"

#define ADDS 1000000

static int cpus, failed;
static volatile int counter;
static struct mutex m;

static void say(const char *what, int ok) {
    puts("locks: ");
    puts(what);
    puts(ok ? "\n" : ": WRONG\n");
    failed |= !ok;
}

static void label(const char *what) { puts("locks: "); puts(what); }

/* 開不出執行緒：說清楚再走，不然看起來像卡住 */
static struct thread *start(int (*fn)(void *), void *arg) {
    struct thread *t = thread_start(fn, arg);
    if (!t) { puts("locks: cannot start a thread\n"); exit(1); }
    return t;
}

/* 等到 pid 有 n 條在睡（tid 不是 0 的話只看那一條）。主機忙的時候要等多久不一定，所以看 ps，不是睡一段固定的時間 */
static int asleep_now(int pid, int tid, int n) {
    static struct psent list[40];
    for (int tries = 0, twice = 0; tries < 500; tries++) {
        int found = 0;
        for (int i = ps(list, 40); i-- > 0; )
            found += list[i].pid == (unsigned)pid && (!tid || list[i].tid == (unsigned)tid) && list[i].state[0] == 'b';
        twice = found == n ? twice + 1 : 0;
        if (twice == 2) return 1;                      /* 連看兩次：不是剛好在等別的東西 */
        sleep(10);
    }
    return 0;
}

static unsigned syscalls(void) { struct sysinfo s; sysinfo(&s); return s.syscalls; }

/* ------------------------------------------------------------ 兩條各加很多次 */
static volatile int here;
static void meet(void) { __sync_fetch_and_add(&here, 1); while (here < 2) if (cpus == 1) yield(); }   /* 都到了才開始，不然先來的已經加完了 */
static int bare(void *arg)   { (void)arg; meet(); for (int i = 0; i < ADDS; i++) counter++; return 0; }
static int locked(void *arg) { (void)arg; meet(); for (int i = 0; i < ADDS; i++) { mutex_lock(&m); counter++; mutex_unlock(&m); } return 0; }

static int both(int (*fn)(void *)) {
    counter = here = 0;
    struct thread *t = start(fn, 0);
    fn(0);
    thread_end(t, 0);
    return counter;
}

static void adding(void) {
    int n = both(bare);
    for (int tries = 0; cpus > 1 && n == 2 * ADDS && tries < 50; tries++) n = both(bare);   /* 一百萬次很快：主機忙的時候，兩顆可能沒有真的同時跑到 */
    say("two threads add a million each, no lock: some are lost when there are two CPUs", n <= 2 * ADDS && (cpus == 1 || n < 2 * ADDS));
    int all = 1;
    for (int i = 0; i < 3; i++) all &= both(locked) == 2 * ADDS;
    say("with a mutex: two million, three times", all && m.state == 0);
}

static void quiet(void) {
    struct cond c = { 0, 0 };
    struct sem s = { 0 };
    unsigned before = syscalls();
    for (int i = 0; i < 10000; i++) {
        mutex_lock(&m);
        cond_signal(&c);
        mutex_unlock(&m);
        sem_up(&s);
        sem_down(&s);
    }
    unsigned used = syscalls() - before - 1;          /* 最後那一次 sysinfo 自己 */
    label("10000 times nobody else wants it: ");
    putd((int)used);
    puts(" system calls\n");
    failed |= used != 0;
}

/* ------------------------------------------------------------ 搶不到的在睡，不是在空轉 */
static int want(void *arg) { (void)arg; mutex_lock(&m); counter = 1; mutex_unlock(&m); return (int)syscalls(); }

static void asleep(void) {
    int v = 0;
    counter = 0;
    mutex_lock(&m);
    struct thread *t = start(want, 0);
    int blocked = asleep_now(getpid(), t->tid, 1);
    int early = counter;
    mutex_unlock(&m);
    thread_end(t, &v);
    say("waiting for a mutex: blocked, not running", blocked && !early && counter == 1);
    label("it took ");
    putd(v - 1);                                      /* 減掉它自己的 sysinfo */
    puts(" system calls: one to sleep, one to wake the next\n");
}

/* ------------------------------------------------------------ 直接用那兩個 system call */
static volatile int words[32];
static volatile int up;
static int napper(void *arg) {
    volatile int *at = arg;
    int e = futex_wait(at, 0);
    __sync_fetch_and_add(&up, 1);
    return e;
}
static void handler(int sig) { (void)sig; }

/* 叫醒一條，緊接著送一個 signal。處理 signal 的時候同一種先擋著，所以第二個只能給剛被叫醒、還沒跑的那一條：
 *  它是被叫醒的，要回 0。回 -EINTR 的話，這一次叫醒就沒有人認帳了 */
static volatile int first;
static void wake_then_signal(int sig) {
    if (!first) return;
    first = 0;
    words[3] = futex_wake(&words[2], 1);
    kill(getpid(), sig);
}
static void both_at_once(void) {
    int v = -1;
    struct thread *t = start(napper, (void *)&words[2]);
    asleep_now(getpid(), t->tid, 1);
    first = 1;
    signal(SIGTERM, wake_then_signal);
    kill(getpid(), SIGTERM);
    thread_end(t, &v);
    signal(SIGTERM, SIG_DFL);
    label("woken, and a signal at the same time: ");
    putd(v);
    puts(words[3] == 1 ? "\n" : ", and not woken\n");
}

static void raw(void) {
    label("another value ");
    putd(futex_wait(&words[0], 7));
    puts(", not aligned ");
    putd(futex_wait((volatile int *)((char *)words + 1), 0));
    puts(", not ours ");
    putd(futex_wait((volatile int *)0x1000, 0));
    puts(", nobody there ");
    putd(futex_wake(&words[0], 1));
    puts("\n");
    /* words[0] 與 words[16] 排在 kernel 的同一條 queue 上；叫一個，另一個不能醒 */
    struct thread *t[4];
    up = 0;
    for (int i = 0; i < 4; i++) t[i] = start(napper, (void *)&words[i == 0 ? 16 : 0]);
    asleep_now(getpid(), 0, 4);
    int woke = futex_wake(&words[0], 2);
    while (up < 2) sleep(10);
    sleep(50);                                        /* 有不該醒的，也讓它醒完 */
    int after = up;
    woke = woke * 10 + futex_wake(&words[0], 9);
    while (up < 3) sleep(10);
    sleep(50);
    label("four sleep on two words of one queue: woke ");
    putd(woke);
    puts(after == 2 && up == 3 ? ", never the wrong one\n" : ", the WRONG one\n");
    failed |= woke != 21 || after != 2 || up != 3;
    futex_wake(&words[16], 1);
    for (int i = 0; i < 4; i++) thread_end(t[i], 0);
    int v = 0, pid = fork();
    if (pid == 0) {
        signal(SIGTERM, handler);
        exit(-futex_wait(&words[1], 0));
    }
    asleep_now(pid, 0, 1);
    label("asleep on the same address in another process: woke ");
    putd(futex_wake(&words[1], 9));
    kill(pid, SIGTERM);
    wait(pid, &v);
    puts("; a signal wakes it: ");
    putd(-v);
    puts("\n");
}

/* ------------------------------------------------------------ 生產者與消費者 */
#define ROOM  8
#define ITEMS 100000
static int ring[ROOM], in, out;
static struct cond not_empty, not_full;
static int consumer(void *arg) {
    int bad = 0;
    (void)arg;
    for (int i = 0; i < ITEMS; i++) {
        mutex_lock(&m);
        while (in == out) cond_wait(&not_empty, &m);
        bad += ring[out++ % ROOM] != i;
        cond_signal(&not_full);
        mutex_unlock(&m);
    }
    return bad;
}
static void line(void) {
    int bad = -1;
    struct thread *t = start(consumer, 0);
    for (int i = 0; i < ITEMS; i++) {
        mutex_lock(&m);
        while (in - out == ROOM) cond_wait(&not_full, &m);
        ring[in++ % ROOM] = i;
        cond_signal(&not_empty);
        mutex_unlock(&m);
    }
    thread_end(t, &bad);
    say("100000 things through a ring of 8: none lost, none twice", bad == 0 && in == ITEMS && out == ITEMS);
}

/* 輪流：每一次都要等到對方那一聲。漏掉一次，兩條就一起睡到天亮 */
static struct cond changed;
static int whose;
static int taker(void *arg) {
    int me = (int)(long)arg;
    for (int i = 0; i < 20000; i++) {
        mutex_lock(&m);
        while (whose != me) cond_wait(&changed, &m);
        whose = !me;
        cond_signal(&changed);
        mutex_unlock(&m);
    }
    return 0;
}
static void turns(void) {
    struct thread *t = start(taker, (void *)1);
    taker(0);
    thread_end(t, 0);
    say("two take turns with a condition variable, 20000 times each", whose == 0);
}

/* 一次叫醒全部 */
static struct cond gate;
static int opened;
static int visitor(void *arg) {
    (void)arg;
    mutex_lock(&m);
    while (!opened) cond_wait(&gate, &m);
    counter++;
    mutex_unlock(&m);
    return 0;
}
static void crowd(void) {
    struct thread *t[5];
    counter = 0;
    for (int i = 0; i < 5; i++) t[i] = start(visitor, 0);
    sleep(100);
    mutex_lock(&m);
    opened = 1;
    cond_broadcast(&gate);
    mutex_unlock(&m);
    for (int i = 0; i < 5; i++) thread_end(t[i], 0);
    say("five wait at the gate, one broadcast lets them all in", counter == 5);
}

/* 兩個 semaphore 一來一往：每一次都有一邊真的要睡 */
static struct sem ping, pong;
static int answer(void *arg) { (void)arg; for (int i = 0; i < 5000; i++) { sem_down(&ping); counter++; sem_up(&pong); } return 0; }
static void rally(void) {
    counter = 0;
    int ok = 1;
    struct thread *t = start(answer, 0);
    for (int i = 0; i < 5000; i++) { sem_up(&ping); sem_down(&pong); ok &= counter == i + 1; }
    thread_end(t, 0);
    say("two semaphores, 5000 times back and forth", ok && ping.value == 0 && pong.value == 0);
}

/* ------------------------------------------------------------ malloc */
static int hoarder(void *arg) {
    int me = (int)(long)arg, bad = 0;
    static char *kept[2][32];
    for (int i = 0; i < 6000; i++) {
        char **p = &kept[me][i % 32];
        int size = 8 + i * 7 % 200;
        if (*p) {
            int old = 8 + (i - 32) * 7 % 200;
            bad += (*p)[0] != (char)(me + 1) || (*p)[old - 1] != (char)(me + 1);
            free(*p);
        }
        *p = malloc((unsigned)size);
        if (!*p) return -1;
        (*p)[0] = (*p)[size - 1] = (char)(me + 1);
    }
    for (int i = 0; i < 32; i++) free(kept[me][i]);
    return bad;
}
static void heap(void) {
    int v = -1;
    struct thread *t = start(hoarder, (void *)1);
    int mine = hoarder(0);
    thread_end(t, &v);
    int before = sbrk(0);
    void *p = malloc(4000);                           /* 全部都還了、也都併回去了：不用再長 */
    say("two threads malloc and free 6000 times each: no block given twice", mine == 0 && v == 0 && p && sbrk(0) == before);
    free(p);
}

int main(void) {
    struct sysinfo s;
    sysinfo(&s);
    cpus = (int)s.cpus;
    adding();
    quiet();
    asleep();
    raw();
    both_at_once();
    line();
    turns();
    crowd();
    rally();
    heap();
    puts(failed ? "locks: FAILED\n" : "locks: all as expected\n");
    return failed;
}
