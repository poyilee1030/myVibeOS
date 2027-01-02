/* =============================================================================
 * races.c — RACES.ELF：兩條執行緒在兩顆 CPU 上搶同一件事（Step 50）
 * =============================================================================
 *  每一項都先在 meet() 對齊，再同時動手，做很多次。kernel 的開機測試還會把「看完」到「去做」之間拉長（race_spin），
 *  沒有鎖的話幾乎每次都撞得到。只有一顆 CPU 時也能跑，只是撞不到。
 *  swap：記憶體只有 8 MB 時，兩條各寫一大塊，一邊寫一邊被搬走（tests/races-swap.keys）
 * ========================================================================== */
#include "ulib.h"

#define PAGE   4096
#define PAGES  32

static volatile int here[2];
static volatile int *page[PAGES];
static volatile int bad, stop;
static int cpus, failed;

static void relax(void) { if (cpus == 1) yield(); }

/* 兩條都到了才一起往下走。空轉著等，不進 kernel：出發的時間才會一樣 */
static void meet(int me) {
    here[me]++;
    while (here[!me] < here[me]) relax();
}

static int both(int (*fn)(void *)) {
    bad = stop = here[0] = here[1] = 0;
    struct thread *t = thread_start(fn, (void *)1);
    if (!t) return -1;
    fn(0);
    thread_end(t, 0);
    return bad;
}

static void say(const char *what, int wrong) {
    failed |= wrong != 0;
    puts("races: ");
    puts(what);
    if (wrong) { puts(": WRONG "); putd(wrong); }
    puts("\n");
}

static unsigned space(int pages) { return (unsigned)mmap(-1, (unsigned)pages * PAGE, 0); }

static void fresh(void) {
    unsigned at = space(PAGES);
    for (int i = 0; i < PAGES; i++) page[i] = (volatile int *)(long)(at + (unsigned)i * PAGE);
}
static void gone(void) { munmap((int)(long)page[0]); }

/* 配了兩份的話，先寫的那一條寫在被蓋掉的那一份上 */
static int touch(void *arg) {
    int me = (int)(long)arg;
    for (int round = 0; round < 10; round++) {
        if (!me) fresh();
        for (int i = 0; i < PAGES; i++) {
            meet(me);
            page[i][me] = me + 1;
            meet(me);
            if (!me) bad += page[i][0] != 1 || page[i][1] != 2;
        }
        meet(me);
        if (!me) gone();
    }
    return 0;
}

/* 剛還掉的頁框裡都是 0xAA。新的一頁在填好之前就看得到的話，第二條會讀到它們 */
static int peek(void *arg) {
    int me = (int)(long)arg;
    for (int round = 0; round < 10; round++) {
        if (!me) {
            fresh();
            for (int i = 0; i < PAGES; i++) for (int j = 0; j < PAGE / 4; j++) page[i][j] = (int)0xAAAAAAAA;
            gone();
            fresh();
        }
        for (int i = 0; i < PAGES; i++) {
            meet(me);
            if (!me) page[i][0] = 1;
            else for (int j = PAGE / 4 - 1; j > PAGE / 4 - 200; j--) bad += page[i][j] != 0;
        }
        meet(me);
        if (!me) gone();
    }
    return 0;
}

static volatile int *shared;                     /* MAP_SHARED：和子行程說話用的 */

/* fork 之後兩條同時寫同一頁：要抄一份，只能抄一次；另一條的 TLB 不能還記得舊的那一份 */
static int split(void *arg) {
    int me = (int)(long)arg, pid = 0;
    if (!me) fresh();
    for (int round = 1; round <= 40; round++) {
        meet(me);
        if (!me) {
            shared[0] = 0;
            for (int i = 0; i < 4; i++) page[i][0] = page[i][1] = 0;
            pid = fork();
            if (pid == 0) {
                while (!shared[0]) sleep(10);
                exit(page[0][0] + page[3][1]);   /* 還是 0：父行程寫的不會跑到這裡 */
            }
        }
        for (int i = 0; i < 4; i++) {
            meet(me);
            page[i][me] = round;
            meet(me);
            bad += page[i][!me] != round;
        }
        if (!me) {
            int code = -1;
            shared[0] = 1;
            wait(pid, &code);
            bad += code != 0;
        }
    }
    meet(me);
    if (!me) gone();
    return 0;
}

/* 子行程已經走了，那一頁只剩自己：不用抄，改成可寫就好。兩條同時來，晚到的那一條看到它已經可寫了，不是錯 */
static int alone(void *arg) {
    int me = (int)(long)arg;
    if (!me) fresh();
    for (int round = 1; round <= 40; round++) {
        meet(me);
        if (!me) {
            for (int i = 0; i < 4; i++) page[i][0] = page[i][1] = 0;
            int pid = fork();
            if (pid == 0) exit(0);
            wait(pid, 0);
        }
        for (int i = 0; i < 4; i++) {
            meet(me);
            page[i][me] = round;
            meet(me);
            bad += page[i][!me] != round;
        }
    }
    meet(me);
    if (!me) gone();
    return 0;
}

/* 一條一直寫，另一條 fork：子行程看到的那一份，從此不會再變 */
static int snapshot(void *arg) {
    if (arg) {
        while (!stop) page[0][0]++;
        return 0;
    }
    for (int i = 0; i < 20; i++) {
        int code = -1, pid = fork();
        if (pid == 0) {
            int before = page[0][0];
            sleep(20);
            exit(before != page[0][0]);
        }
        wait(pid, &code);
        bad += code != 0;
    }
    stop = 1;
    return 0;
}

/* 一條一直寫，另一條把那一頁拿掉：寫的那條要馬上 #PF，不是繼續寫進已經還掉的頁框 */
static int writer(void *arg) { (void)arg; for (;;) page[0][0]++; return 0; }
static int pull(void) {
    int code = -99, pid = fork();
    if (pid == 0) {
        fresh();
        page[0][0] = 0;
        thread_start(writer, 0);
        sleep(30);
        gone();
        sleep(100);
        exit(3);
    }
    wait(pid, &code);
    return code != -1;
}

/* 兩條一起長 heap：每一塊只能給一個人 */
#define GROWN 200
static int grown[2][GROWN];
static int grow(void *arg) {
    int me = (int)(long)arg;
    meet(me);
    for (int i = 0; i < GROWN; i++) {
        grown[me][i] = (int)(long)sbrk(PAGE);
        *(int *)(long)grown[me][i] = me * GROWN + i;
    }
    meet(me);
    for (int i = 0; i < GROWN; i++) if (*(int *)(long)grown[me][i] != me * GROWN + i) __sync_fetch_and_add(&bad, 1);
    return 0;
}
static int heap(void) {
    int code = -99, pid = fork();
    if (pid == 0) {
        int from = (int)(long)sbrk(0), wrong = both(grow);
        exit((wrong || (int)(long)sbrk(0) - from != 2 * GROWN * PAGE) ? 1 : 0);
    }
    wait(pid, &code);
    return code;
}

static int maps(void *arg) {
    int me = (int)(long)arg;
    meet(me);
    for (int i = 0; i < 300; i++) {
        volatile int *at = (volatile int *)(long)space(2);
        at[0] = at[PAGE / 4] = me * 1000 + i;
        if (at[0] != me * 1000 + i || at[PAGE / 4] != at[0]) __sync_fetch_and_add(&bad, 1);
        munmap((int)(long)at);
    }
    return 0;
}

/* 一條在寫 pipe，另一條同時把那個 fd 關掉，或換成一個檔案。拿到的是哪一個都可以，碰到已經還掉的不行 */
static int ends[2], notes;
static int closing(void *arg) {
    int me = (int)(long)arg;
    for (int i = 0; i < 300; i++) {
        char c = 'x';
        if (!me) { pipe(ends); write(ends[1], &c, 1); lseek(notes, 0, SEEK_SET); }
        meet(me);
        if (!me) {
            if (i & 1) close(ends[1]); else dup2(notes, ends[0]);
        } else {
            int n = i & 1 ? write(ends[1], &c, 1) : read(ends[0], &c, 1);
            bad += n != 1 && !(i & 1 && n == -EBADF);
        }
        meet(me);
        if (!me) { close(ends[0]); close(ends[1]); }
    }
    return 0;
}

/* 一條從 pipe 讀進跨兩頁的地方，另一條一直 fork：kernel 弄好第一頁、去弄第二頁的時候，第一頁又變回唯讀了 */
static int refill(void *arg) {
    if (arg) {
        char *at = (char *)(long)page[1] - 4, out[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
        while (!stop) {
            for (int i = 0; i < 4; i++) at[i] = 0;
            write(ends[1], out, 8);
            bad += read(ends[0], at, 8) != 8;
            for (int i = 0; i < 8; i++) bad += at[i] != out[i];
        }
        return 0;
    }
    for (int i = 0; i < 150; i++) {
        int pid = fork();
        if (pid == 0) exit(0);
        for (volatile int wait = i * 100; wait; wait--) { }   /* 過一下再一次，每次隔得不一樣久：總有幾次剛好在它弄好第一頁的時候 */
        int next = fork();
        if (next == 0) exit(0);
        wait(pid, 0);
        wait(next, 0);
    }
    stop = 1;
    return 0;
}

/* 一個 signal，兩條同時走到門口：只有一條拿得到，另一條要看得出來已經沒有了 */
static volatile int handled;
static void handler(int sig) { (void)sig; __sync_fetch_and_add(&handled, 1); }
static int doors(void *arg) {
    if (arg) {
        while (!stop) getpid();
        return 0;
    }
    for (int i = 1; i <= 300; i++) {
        kill(getpid(), SIGTERM);
        while (handled < i) relax();
        bad += handled != i;
    }
    stop = 1;
    return 0;
}

static unsigned big;
static int count;
static int press(void *arg) {
    int me = (int)(long)arg;
    for (int round = 1; round <= 3; round++) {
        for (int i = 0; i < count; i++) ((volatile int *)(long)(big + (unsigned)i * PAGE))[me] = round * 10000 + me * 5000 + i;
        meet(me);
        for (int i = 0; i < count; i++) {
            int got = ((volatile int *)(long)(big + (unsigned)i * PAGE))[!me];
            if (got != round * 10000 + !me * 5000 + i) __sync_fetch_and_add(&bad, 1);
        }
        meet(me);
    }
    return 0;
}

int main(int argc, char **argv) {
    (void)argv;
    struct sysinfo s;
    sysinfo(&s);
    cpus = (int)s.cpus;
    if (argc > 1) {
        count = (int)(s.free_frames - s.promised) + 250;   /* 比空的頁框多：一定要搬 */
        big = space(count);
        say("two threads write the same pages while they are moved to the disk and back", both(press));
        return failed;
    }
    touch_all();                                 /* 自己的程式與資料先弄進來：下面搶的才只有測試的那一頁 */
    shared = (volatile int *)(long)mmap(-1, PAGE, MAP_SHARED);
    notes = open("/NOTES.TXT");
    say("both touch a new page first: one frame, 320 times", both(touch));
    say("a new page is never seen before it is filled", both(peek));
    say("both write a shared page after fork: one copy, 160 times", both(split));
    say("both write a page whose other owner is gone, 160 times", both(alone));
    fresh();
    say("one keeps writing while the other forks: no child saw it change", both(snapshot));
    gone();
    int wrong = 0;
    for (int i = 0; i < 5; i++) wrong += pull();
    say("one unmaps a page the other keeps writing: page fault, 5 times", wrong);
    say("both grow the heap: every block once", heap());
    say("both map and unmap", both(maps));
    say("one closes or replaces the pipe the other is using", both(closing));
    fresh();
    pipe(ends);
    say("one reads a pipe into two pages while the other forks", both(refill));
    gone();
    signal(SIGTERM, handler);
    say("300 signals, two threads at the door: each handled once", both(doors));
    puts(failed ? "races: FAILED\n" : "races: all as expected\n");
    return failed;
}
