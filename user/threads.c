/* =============================================================================
 * threads.c — 執行緒的測試（Step 49）
 * =============================================================================
 *  threads        每一段都跑一次，結束碼 0 = 全部和預期一樣
 *  threads stuck  三條：一條空轉、一條睡在讀鍵盤、一條在 sleep。給 Ctrl+C 一次停掉
 *  threads slow   兩條碰同一頁還在硬碟上的檔案。開機測試叫它，那時讀硬碟會睡
 *
 *  會把整個行程弄死的，都放在 fork 出來的子行程裡做，再看它的結束碼。
 * ========================================================================== */
#include "ulib.h"

static int failed;

static void say(const char *what, int ok) {
    puts("threads: ");
    puts(what);
    puts(ok ? "\n" : ": WRONG\n");
    failed |= !ok;
}

static void label(const char *what) {
    puts("threads: ");
    puts(what);
}

/* 子行程跑 fn，回傳它的結束碼 */
static int child(void (*fn)(void)) {
    int code = -99, pid = fork();
    if (pid == 0) {
        fn();
        exit(0);
    }
    wait(pid, &code);
    return code;
}

/* ------------------------------------------------------------ 共用什麼、各自有什麼 */
static volatile int cells[16];
static volatile int turn;
static volatile unsigned local_at[2], global_at[2], ids[2], pids[2];

/* 一條寫偶數格、一條寫奇數格，每寫一格就讓給另一條 */
static int writer(void *arg) {
    int me = (int)(long)arg, mine = me;
    local_at[me] = (unsigned)(long)&mine;
    global_at[me] = (unsigned)(long)&turn;
    ids[me] = (unsigned)gettid();
    pids[me] = (unsigned)getpid();
    for (int i = me; i < 16; i += 2) {
        while (turn != i) yield();
        cells[i] = 100 + i;
        turn = i + 1;
    }
    return 40 + mine;
}

static int fd_used;
static char got[8];

static int goes_away(void *arg) {
    (void)arg;
    fd_used = open("notes.txt");
    return chdir("docs");
}

/* fd 與目前目錄也是行程的：那一條打開的檔案這一條讀得到，它換了目錄，大家都換了 */
static void belongings(void) {
    char where[8];
    int e = -1;
    thread_end(thread_start(goes_away, 0), &e);
    int n = read(fd_used, got, 2), len = getcwd(where, sizeof where);
    close(fd_used);
    say("a file opened and a directory entered in the other thread are ours too", e == 0 && n == 2 && got[0] == '0' && len == 5 && where[1] == 'D');
    chdir("/");
}

static volatile int stop;
static int busy(void *arg) { (void)arg; while (!stop) { } return 0; }

static struct psent list[136];
static int rows_of(int pid) {
    int n = ps(list, 136), rows = 0;
    for (int i = 0; i < n; i++) rows += list[i].pid == (unsigned)pid;
    return rows;
}

/* 兩條都不讓出、不呼叫 kernel，加上問的這一條。Step 50 起有幾顆 CPU 就同時跑幾條（最多三條）；Step 49 時不管幾顆都是一條 */
static void at_once(void) {
    struct thread *t[2];
    int most = 0;
    for (int i = 0; i < 2; i++) t[i] = thread_start(busy, 0);
    for (int k = 0; k < 20; k++) {
        int n = ps(list, 136), on = 0;
        for (int i = 0; i < n; i++) on += list[i].pid == (unsigned)getpid() && list[i].cpu >= 0;
        if (on > most) most = on;
        sleep(10);
    }
    stop = 1;
    for (int i = 0; i < 2; i++) thread_end(t[i], 0);
    struct sysinfo s;
    sysinfo(&s);
    say("two busy threads and this one: as many at once as there are CPUs", most == (s.cpus < 3 ? (int)s.cpus : 3));
}

static void share(void) {
    int v[2] = { 0, 0 }, whole = 1;
    struct thread *t[2];
    for (int i = 0; i < 2; i++) t[i] = thread_start(writer, (void *)(long)i);
    int again = t[0] ? t[0]->tid : 0;
    for (int i = 0; i < 2; i++) whole &= t[i] && thread_end(t[i], &v[i]) == 0;
    for (int i = 0; i < 16; i++) whole &= cells[i] == 100 + i;
    say("two threads took turns filling one array", whole);
    label("the same global, locals ");
    putd((int)(local_at[0] > local_at[1] ? local_at[0] - local_at[1] : local_at[1] - local_at[0]));
    puts(" bytes apart\n");
    failed |= global_at[0] != global_at[1];
    say("one pid, two thread numbers", pids[0] == (unsigned)getpid() && pids[1] == pids[0] && ids[0] != ids[1] && ids[0] != pids[0]);
    label("join returned ");
    putd(v[0]);
    puts(" and ");
    putd(v[1]);
    puts("; joining again ");
    putd(thread_join(again, 0));
    puts(", myself ");
    putd(thread_join(gettid(), 0));
    puts(", a bad pointer ");
    putd(thread_join(gettid(), (int *)0x1000));
    int pid = fork(), code = -1;
    if (pid == 0) exit(6);
    puts(", a thread of another process ");
    putd(thread_join(pid, 0));
    wait(pid, &code);
    puts("\n");
    failed |= code != 6;
}

/* ------------------------------------------------------------ 一條睡著，另一條照樣跑；關掉別人正在用的 */
static int reader(void *arg) {
    (void)arg;
    return read(fd_used, got, sizeof got);
}

static void asleep(void) {
    int p[2], n = 0;
    unsigned work = 0;
    pipe(p);
    fd_used = p[0];
    struct thread *t = thread_start(reader, 0);
    for (int i = 0; i < 20; i++) {
        for (int k = 0; k < 1000; k++) work += (unsigned)k;
        yield();
    }
    write(p[1], "hello", 5);
    thread_end(t, &n);
    say("one slept in read while the other worked", work == 20 * 499500u && n == 5 && got[0] == 'h');

    /* 讀的人睡著的時候，把它手上的那個 fd 關掉，再配很多別的東西蓋掉可能還回去的記憶體。它手上那一份還在：寫得進去、也讀得到 */
    n = 0;
    got[0] = 0;
    t = thread_start(reader, 0);
    sleep(20);
    int closed = close(p[0]), q[2];
    pipe(q);
    write(q[1], "WRONG", 5);
    int wrote = write(p[1], "again", 5);
    thread_end(t, &n);
    close(q[0]);
    close(q[1]);
    close(p[1]);
    say("closed a pipe somebody was reading: he still got the data", closed == 0 && wrote == 5 && n == 5 && got[0] == 'a');
    label("reading it now ");
    putd(read(fd_used, got, 1));
    puts("\n");

    /* socket：關掉之後馬上再開一個，很可能就是同一塊記憶體 */
    fd_used = socket(SOCK_UDP, 200);
    connect(fd_used, IP4(10, 0, 2, 2), 9);
    t = thread_start(reader, 0);
    sleep(20);
    close(fd_used);
    int other = socket(SOCK_UDP, 0);
    thread_end(t, &n);
    close(other);
    label("closed a socket somebody was reading: he timed out with ");
    putd(n);
    puts("\n");
}

static int answer(void *arg) {
    (void)arg;
    return accept(fd_used);
}

static void leave_accept(void) {
    fd_used = socket(SOCK_TCP, 0);
    bind(fd_used, 81);
    listen(fd_used, 1);
    thread_start(answer, 0);
    sleep(20);
    close(fd_used);
    exit(6);
}

/* 兩條同時要 fd：號碼是睡過一覺之後才填的，不能兩條拿到同一個 */
static int opener(void *arg) {
    (void)arg;
    int a = open("NOTES.TXT"), b = open("HELLO.ELF");
    return a < 0 || b < 0 ? -1 : a * 16 + b;
}

static void many_fds(void) {
    int v[2] = { -1, -1 }, seen = 0, twice = 0;
    struct thread *t[2];
    for (int i = 0; i < 2; i++) t[i] = thread_start(opener, 0);
    for (int i = 0; i < 2; i++) thread_end(t[i], &v[i]);
    for (int i = 0; i < 4; i++) {
        int fd = v[i / 2] >> (i & 1 ? 0 : 4) & 15;
        twice |= seen >> fd & 1;
        seen |= 1 << fd;
        close(fd);
    }
    say("four opens in two threads gave four different fds", v[0] > 0 && v[1] > 0 && !twice);
}

/* ------------------------------------------------------------ 結束：這一條，或整個行程 */
static int sleeper(void *arg)  { (void)arg; sleep(60000); return 0; }
static int leaver(void *arg)   { exit((int)(long)arg); return 0; }
static int breaker(void *arg)  { *(volatile int *)arg = 1; return 0; }
static int late(void *arg)     { sleep(50); puts(arg); return 9; }
static int returner(void *arg) { return (int)(long)arg; }

static void other_exits(void)  { thread_start(sleeper, 0); thread_start(leaver, (void *)5); sleep(60000); }
static void main_returns(void) { thread_start(sleeper, 0); sleep(10); }
static void other_faults(void) { thread_start(breaker, (void *)0x1000); sleep(60000); }
static void main_leaves(void)  { thread_start(late, "threads: the first thread left, the second one goes on\n"); thread_exit(3); }

/* 堆疊 16 KB，底下空一頁：用超過的時候碰到的是空的那一頁，不是別人的堆疊 */
static int deep(void *arg) {
    volatile char big[1024];
    big[0] = 1;
    return (long)arg ? deep((void *)((long)arg - 1)) + big[0] : 0;
}
static int neighbour(void *arg) {
    (void)arg;
    volatile int mine[2000];
    for (int i = 0; i < 2000; i++) mine[i] = i;
    for (;;) {
        for (int i = 0; i < 2000; i++) if (mine[i] != i) exit(1);
        yield();
    }
    return 0;
}
static void overflow(void) { thread_start(neighbour, 0); thread_start(deep, (void *)30); sleep(60000); }

static void endings(void) {
    int a = child(other_exits), b = child(main_returns), c = child(leave_accept);
    label("exit in another thread ");
    putd(a);
    puts(", main returned ");
    putd(b);
    puts(", closed while accepting ");
    putd(c);
    puts("\n");
    a = child(other_faults);                     /* kernel 會印是誰、碰了哪裡 */
    label("a wild pointer in another thread ");
    putd(a);
    puts("\n");
    a = child(main_leaves);
    label("its exit code ");
    putd(a);
    puts("\n");
    a = child(overflow);
    label("a stack that is too deep ");
    putd(a);
    puts("\n");
}

/* ------------------------------------------------------------ fork、exec、wait、signal */
static int count_me(void) {
    return rows_of(getpid());
}

static int forker(void *arg) {
    (void)arg;
    int code = -99, pid = fork();
    if (pid == 0) exit(count_me() * 10 + (gettid() == getpid()));
    wait(pid, &code);
    return code;
}

static int runner(void *arg) {
    (void)arg;
    char *argv[] = { "threads", "alone", 0 };
    execv("/THREADS.ELF", argv);
    return -1;
}
static void other_execs(void) { thread_start(sleeper, 0); thread_start(runner, 0); for (;;) { } }

static int waiter(void *arg) { return wait((int)(long)arg, 0); }

static void families(void) {
    int v = 0, a = 0, b = 0;
    struct thread *t = thread_start(forker, 0), *s = thread_start(sleeper, 0);
    thread_end(t, &v);
    label("fork in a thread: the child has ");
    putd(v / 10);
    puts(v % 10 ? " thread, and it is number one; we have " : " thread, with the WRONG number; we have ");
    putd(count_me());
    puts("\n");
    label("exec in a thread: the new program has ");
    putd(child(other_execs));
    puts(" thread\n");
    (void)s;                                     /* 它還在睡：結束的時候一起走 */
    int pid = fork();
    if (pid == 0) { sleep(50); exit(0); }
    t = thread_start(waiter, (void *)(long)pid);
    s = thread_start(waiter, (void *)(long)pid);
    thread_end(t, &a);
    thread_end(s, &b);
    label("two threads waiting for one child: ");
    putd(a > b ? a : b);
    puts(" and ");
    putd(a > b ? b : a);
    puts("\n");
}

static volatile int calls, broken;
static void handler(int sig) { (void)sig; calls++; }
static int napper(void *arg) { (void)arg; if (sleep(300) != 0) broken++; return 0; }
static void all_asleep(void) { thread_start(sleeper, 0); sleep(60000); }

/* 送的人看到有一條醒著，就不叫醒睡著的；可是那一條正要走，不會再到門口。兩顆 CPU 才撞得到：它在大鎖外面等我送完 */
static volatile int *shared;
static int goer(void *arg) { (void)arg; shared[0] = 1; while (!shared[1]) { } return 0; }
static void one_leaves(void) { thread_start(goer, 0); sleep(2000); exit(77); }

static void leaving(void) {
    int good = 0;
    shared = (volatile int *)(long)mmap(-1, 4096, MAP_SHARED);
    for (int i = 0; i < 10; i++) {
        int code = -99;
        shared[0] = shared[1] = 0;
        int pid = fork();
        if (pid == 0) one_leaves();
        while (!shared[0]) { }
        sleep(10);
        struct sysinfo then, now;
        sysinfo(&then);
        shared[1] = 1;
        kill(pid, SIGTERM);
        wait(pid, &code);
        sysinfo(&now);
        good += code == 128 + SIGTERM && now.ticks - then.ticks < now.hz;   /* 沒有人叫醒它的話，要等它自己睡醒 */
    }
    munmap((int)(long)shared);
    label("a signal while one thread leaves and the other sleeps: ");
    putd(good);
    puts(" of 10 stopped at once\n");
}

/* 兩個行程各 16 條：ps 要全部列得出來 */
static void fill(void) { for (int i = 0; i < 15; i++) thread_start(sleeper, 0); }
static void crowd(void) {
    int pid = fork();
    if (pid == 0) { fill(); sleep(60000); }
    int other = fork();
    if (other == 0) { fill(); sleep(60000); }
    sleep(100);
    label("ps shows ");
    putd(rows_of(pid));
    puts(" and ");
    putd(rows_of(other));
    puts(" threads of two full processes\n");
    kill(pid, SIGKILL);
    kill(other, SIGKILL);
    wait(pid, 0);
    wait(other, 0);
}

static void signals(void) {
    signal(SIGTERM, handler);
    struct thread *t[3];
    for (int i = 0; i < 3; i++) t[i] = thread_start(napper, 0);
    sleep(20);
    int parent = getpid(), pid = fork(), code = -99;
    if (pid == 0) {
        kill(parent, SIGTERM);
        exit(0);
    }
    while (wait(pid, 0) == -EINTR) broken++;     /* 叫醒的可能是我 */
    for (int i = 0; i < 3; i++) thread_end(t[i], 0);
    label("one signal, handled ");
    putd(calls);
    puts(" time, woke up ");
    putd(broken);
    puts(" of 4 sleepers\n");
    signal(SIGTERM, (void *)SIG_DFL);
    pid = fork();
    if (pid == 0) all_asleep();
    sleep(30);
    kill(pid, SIGTERM);
    wait(pid, &code);
    label("killed while every thread slept: ");
    putd(code);
    puts("\n");
}

/* ------------------------------------------------------------ 開開關關，東西都還回來 */
static unsigned used(void) {
    struct sysinfo s;
    sysinfo(&s);
    return s.free_frames - s.promised + s.heap_pages;
}
static unsigned promised(void) {
    struct sysinfo s;
    sysinfo(&s);
    return s.promised;
}
static unsigned heap_used(void) {
    struct sysinfo s;
    sysinfo(&s);
    return s.heap_pages * 4096 - s.heap_free;
}

static void many(void) {
    touch_all();
    int bad = 0, v;
    thread_end(thread_start(returner, 0), 0);    /* 先做一次：這一區的 page table 第一次用到才配 */
    unsigned frames = used(), bytes = heap_used();
    for (int i = 0; i < 200; i++) {
        struct thread *t = thread_start(returner, (void *)(long)i);
        bad |= !t || thread_end(t, &v) != 0 || v != i;
    }
    say("200 threads came and went, frames, promises and heap as before", !bad && used() == frames && heap_used() == bytes);

    struct thread *t[20];
    int n = 0;
    while (n < 20 && (t[n] = thread_start(returner, 0)) != 0) n++;
    char extra[64];
    label("at most ");
    putd(n + 1);
    puts(" at the same time, one more ");
    putd(thread_create(returner, 0, extra + sizeof extra));
    puts(", a bad stack ");
    for (int i = 0; i < n; i++) thread_end(t[i], 0);
    putd(thread_create(returner, 0, (void *)0x1000));
    puts("\n");
    say("and everything came back again", used() == frames && heap_used() == bytes);
}

/* ------------------------------------------------------------ 開機測試叫的：那時每讀一個磁區就讓出 CPU，等於「讀硬碟會睡」 */
static const char *volatile page;

static int toucher(void *arg) { return page[(long)arg]; }
static int stealer(void *arg) { exit(page[(long)arg]); return 0; }   /* 讀得到的話，整個行程用那個字元當結束碼 */

static void map_notes(void) {
    int fd = open("NOTES.TXT");
    page = (const char *)(long)mmap(fd, 100, 0);
    close(fd);
}

/* 一條在等硬碟，另一條也碰同一頁：只能配一次 */
static int same_page(void) {
    int v[2] = { 0, 0 };
    map_notes();
    struct thread *t[2];
    for (int i = 0; i < 2; i++) t[i] = thread_start(toucher, (void *)(long)i);
    for (int i = 0; i < 2; i++) thread_end(t[i], &v[i]);
    int ok = v[0] == page[0] && v[1] == page[1] && v[0] != 0;
    munmap((int)(long)page);
    return ok;
}

/* 一條在等硬碟，另一條把那一段拿掉：等的那條要死在 #PF，不是讀到一頁已經不該在的 */
static void pull_away(void) {
    touch_all();
    map_notes();
    thread_start(stealer, 0);
    yield();
    munmap((int)(long)page);
    sleep(60000);
}

static int slow_disk(void) {
    touch_all();
    thread_end(thread_start(returner, 0), 0);
    unsigned frames = used(), owed = promised();
    say("two threads waited for the same page of a file, one copy", same_page() && promised() == owed);   /* 配兩次的話，答應過的會少一頁 */
    int code = child(pull_away);
    label("the page was unmapped while a thread waited for it ");
    putd(code);
    puts("\n");
    say("frames and promises as before", used() == frames);
    many_fds();
    return failed;
}

static int spin(void *arg) { (void)arg; for (;;) { } return 0; }
static int typist(void *arg) { (void)arg; return read(0, got, 1); }

/* 一條在等鍵盤，另一條把它要放字的地方 munmap 掉：那個字要留給下一個讀的人 */
static int page_reader(void *arg) { return read(0, arg, 1); }
static int typed(void) {
    int at = mmap(-1, 4096, 0), v = 0;
    struct thread *t = thread_start(page_reader, (void *)(long)at);
    sleep(50);
    munmap(at);
    puts("threads: nowhere to put it, type x\n");
    thread_end(t, &v);
    label("that read returned ");
    putd(v);
    int n = read(0, got, 1);
    got[1] = 0;
    puts(", the next one got ");
    puts(n == 1 ? got : "NOTHING");
    puts("\n");
    return 0;
}

static int same(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

int main(int argc, char **argv) {
    if (argc > 1) {
        if (same(argv[1], "alone")) return count_me() == 1 && gettid() == getpid() ? 1 : 99;
        if (same(argv[1], "slow")) return slow_disk();
        if (same(argv[1], "typed")) return typed();
        thread_start(spin, 0);
        thread_start(typist, 0);
        puts("threads: three of them, press Ctrl+C\n");
        sleep(60000);
        return 0;
    }
    share();
    belongings();
    at_once();
    asleep();
    many_fds();
    endings();
    signals();
    leaving();
    crowd();
    many();
    families();
    puts(failed ? "threads: FAILED\n" : "threads: all as expected\n");
    return failed;
}
