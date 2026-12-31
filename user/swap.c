/* =============================================================================
 * swap.c — 要的記憶體比全部的頁框還多（Step 36）
 * =============================================================================
 *  每一頁寫上自己的號碼，之後從頭讀一遍：搬出去、讀回來，拿到的要是自己的那一頁。
 *  kernel 在 8 MB 的機器上開機時會跑它（tests/swap.expect）；別的機器可以在 shell 打 swap，只是要寫滿整個記憶體，比較久。
 *  結束碼 0 = 全部和預期一樣。
 * ========================================================================== */
#include "ulib.h"

#define PAGE  4096
#define EXTRA 300                               /* 比空的頁框多這麼多頁；swap 區有 512 頁 */
#define KEEP  32                                /* kernel 自己留的 */

static struct sysinfo was, now;
static const volatile char table[PAGE] = { 1 };   /* text 裡很少用到的一頁：記憶體不夠時該丟的就是它。檔案系統只剩十幾 KB，不能再大 */
static char buf[9000];
static int ok = 1;

static void check(int good) { ok &= good; }

static int code_of(int pid) {
    int code = -99;
    wait(pid, &code);
    return code;
}

static int room(void) {                         /* 還沒答應給人的空頁框 */
    sysinfo(&now);
    return (int)(now.free_frames - now.promised);
}

static int *page(char *p, int i) { return (int *)(p + i * PAGE); }

static void fill(char *p, int n, int seed) {    /* 第一個與最後一個字：整頁都要搬對 */
    for (int i = 0; i < n; i++) {
        page(p, i)[0] = seed + i;
        page(p, i)[1023] = ~(seed + i);
    }
}

static int wrong(char *p, int n, int seed) {
    int bad = 0;
    for (int i = 0; i < n; i++) bad += page(p, i)[0] != seed + i || page(p, i)[1023] != ~(seed + i);
    return bad;
}

static void push_out(void) {                    /* 寫滿全部的頁框與 swap 再還掉：之前沒在用的頁都被擠到硬碟上 */
    int n = room() + (int)(now.swap_pages - now.swap_used) - KEEP - 8;   /* 幾乎是能要的全部 */
    char *p = (char *)mmap(-1, n * PAGE, 0);
    fill(p, n, 5);
    fill(p, n, 5);
    munmap((int)p);
}

int main(void) {
    sysinfo(&was);
    int sum = table[0] + table[PAGE - 1];           /* 用一次 */
    int n = room() + EXTRA;
    char *p = (char *)mmap(-1, n * PAGE, 0);
    if ((int)p < 0) {
        puts("swap: more memory than there is: "); putd((int)p); puts("\n");
        return 1;
    }
    fill(p, n, 1000);
    int bad = wrong(p, n, 1000), full = room();
    puts("swap: wrote 300 pages more than there are frames, read them all: "); putd(bad); puts(" wrong\n");
    int out = (int)(now.swapped_out - was.swapped_out), in = (int)(now.swapped_in - was.swapped_in);
    puts("swap: pages went out: "); puts(out >= EXTRA ? "yes" : "NO"); puts(", came back: "); puts(in >= EXTRA ? "yes" : "NO");
    puts(", text dropped: "); puts(now.text_dropped > was.text_dropped ? "yes" : "NO"); puts(", still there: "); putd(sum + table[0] + table[PAGE - 1] == 2); puts("\n");
    check(bad == 0 && full < EXTRA && out >= EXTRA && in >= EXTRA && now.text_dropped > was.text_dropped && sum + table[0] + table[PAGE - 1] == 2);
    munmap((int)p);
    sysinfo(&now);
    puts("swap: after munmap: "); puts(now.swap_used < 20 ? "the slots are free again\n" : "the slots are still TAKEN\n");
    check(now.swap_used < 20);                  /* 自己的 .bss、堆疊可能還有幾頁在那裡 */

    /* fork 的時候頁在硬碟上 */
    char *q = (char *)mmap(-1, 200 * PAGE, 0);
    fill(q, 200, 7000);
    push_out();
    sysinfo(&now);
    int away = now.swap_used >= 150;
    int pid = fork();
    if (pid == 0) {
        for (int i = 0; i < 200; i += 2) page(q, i)[0] = 1;
        for (int i = 0; i < 200; i++) if (page(q, i)[0] != (i % 2 ? 7000 + i : 1) || page(q, i)[1023] != ~(7000 + i)) return 1;
        return 0;
    }
    int c = code_of(pid);
    bad = wrong(q, 200, 7000);
    puts("swap: fork with 200 pages on the disk: "); puts(away ? "" : "(they were NOT on the disk) "); puts("child "); putd(c); puts(", parent "); putd(bad); puts(" wrong\n");
    check(away && c == 0 && bad == 0);
    push_out();
    if ((pid = fork()) == 0) return 0;          /* 一頁都沒讀回來就結束 */
    c = code_of(pid);
    if ((pid = fork()) == 0) return wrong(q, 200, 7000) != 0;
    bad = wrong(q, 200, 7000);                  /* 兩邊同時讀同一格 */
    c |= code_of(pid);
    puts("swap: two more children: "); putd(c); puts(", parent "); putd(bad); puts(" wrong\n");
    check(c == 0 && bad == 0);

    /* system call 的緩衝區在硬碟上 */
    push_out();
    int fd = creat("swap.tmp"), w = write(fd, q + 100, 9000);
    close(fd);
    push_out();
    fd = open("swap.tmp");
    int r = read(fd, q + 50 * PAGE + 100, 9000);
    close(fd);
    unlink("swap.tmp");
    int same = 1;
    for (int i = 0; i < 9000; i++) same &= q[100 + i] == q[50 * PAGE + 100 + i];
    puts("swap: write() and read() with buffers on the disk: "); putd(w); puts(", "); putd(r); puts(same ? ", the same bytes\n" : ", DIFFERENT bytes\n");
    check(w == 9000 && r == 9000 && same);
    push_out();
    int fds[2];
    pipe(fds);
    w = write(fds[1], q + PAGE - 200, 400);     /* 跨兩頁，兩頁都不在 */
    push_out();
    r = read(fds[0], buf + PAGE - 200, 400);
    same = 1;
    for (int i = 0; i < 400; i++) same &= buf[PAGE - 200 + i] == q[PAGE - 200 + i];
    close(fds[0]);
    close(fds[1]);
    puts("swap: a pipe, the same way: "); putd(w); puts(", "); putd(r); puts(same ? ", the same bytes\n" : ", DIFFERENT bytes\n");
    check(w == 400 && r == 400 && same);
    munmap((int)q);

    /* 共用的頁不搬：搬了之後父子各讀一份回來，就不是同一份了。也不能把最後幾個頁框都拿去共用 */
    volatile int *sh = (volatile int *)mmap(-1, 4 * PAGE, MAP_SHARED);
    sh[0] = 1;
    push_out();
    if ((pid = fork()) == 0) {
        sh[0] = 42;
        sh[3 * PAGE / 4] = 43;
        return 0;
    }
    c = code_of(pid);
    int greedy = mmap(-1, (room() - 10) * PAGE, MAP_SHARED);
    puts("swap: shared memory while others are pushed out: "); putd(sh[0]); puts(" and "); putd(sh[3 * PAGE / 4]); puts("; all but 10 frames, shared: "); putd(greedy); puts("\n");
    check(c == 0 && sh[0] == 42 && sh[3 * PAGE / 4] == 43 && greedy == -ENOMEM);
    munmap((int)sh);

    /* 給不起的共用映射當場說不夠，不要先把大家的頁搬光才說 */
    sysinfo(&was);
    greedy = mmap(-1, (room() + (int)(now.swap_pages - now.swap_used)) * PAGE, MAP_SHARED);
    sysinfo(&now);
    puts("swap: more shared memory than there can be: "); putd(greedy); puts(", pages moved for nothing: "); putd((int)(now.swapped_out - was.swapped_out)); puts("\n");
    check(greedy == -ENOMEM && now.swapped_out == was.swapped_out);

    /* 有人把頁框用光、去睡了：別人還是可以 fork，它放著不用的頁先搬走 */
    int go[2], ready[2], more[8], kids[5], started = 0;
    pipe(go);
    pipe(ready);
    if ((pid = fork()) == 0) {
        close(go[1]);
        n = room() + 60;
        p = (char *)mmap(-1, n * PAGE, 0);
        if ((int)p > 0) fill(p, n, 9);
        write(ready[1], "x", 1);
        read(go[0], buf, 1);                    /* 沒有人寫：大家都關掉寫端才醒 */
        return (int)p < 0 || wrong(p, n, 9);
    }
    read(ready[0], buf, 1);
    for (int i = 0; i < 4; i++) pipe(more + 2 * i);   /* kernel 自己也再拿幾頁 */
    for (int i = 0; i < 5; i++) {
        if ((kids[i] = fork()) == 0) {
            close(go[1]);
            read(go[0], buf, 1);
            return 0;
        }
        started += kids[i] > 0;
    }
    close(go[0]);
    close(go[1]);
    close(ready[0]);
    close(ready[1]);
    for (int i = 0; i < 8; i++) close(more[i]);
    c = code_of(pid);
    for (int i = 0; i < 5; i++) if (kids[i] > 0) c |= code_of(kids[i]);
    puts("swap: one process took all the frames and sleeps, then 5 forks: "); putd(started); puts(" started, "); putd(c); puts("\n");
    check(started == 5 && c == 0);

    /* 一直在用的頁留著，用過一次就放著的走：比頁框多的頁從頭到尾繞 3 圈，每 30 頁就回來碰這 60 頁一次。
     * 第一圈還分不出來（每一頁都剛用過），所以每頁最多出去一次；不看 A 的話，每繞一圈就出去一次 */
    char *hot = (char *)mmap(-1, 60 * PAGE, 0);
    int back = 0;
    n = room() + EXTRA;
    p = (char *)mmap(-1, n * PAGE, 0);
    fill(hot, 60, 1);
    for (int i = 0; i < 3 * n; i++) {
        page(p, i % n)[0] = i;
        if (i % 30 == 0) {
            sysinfo(&was);
            for (int k = 0; k < 60; k++) page(hot, k)[1]++;
            sysinfo(&now);
            back += (int)(now.swapped_in - was.swapped_in);
        }
    }
    puts("swap: 3 times around more than the memory, 60 pages in use all the time: "); puts(back < 90 ? "they stayed\n" : "they went out AGAIN AND AGAIN\n");
    check(back < 90 && wrong(hot, 60, 1) == 0);
    munmap((int)p);
    munmap((int)hot);

    /* 兩個一起跑，加起來比頁框多 */
    int kid[2], each = room() / 2 + 100;
    for (int k = 0; k < 2; k++) {
        if ((kid[k] = fork()) == 0) {
            char *m = (char *)mmap(-1, each * PAGE, 0);
            if ((int)m < 0) return 2;
            for (int i = 0; i < each; i += 50) {
                fill(m + i * PAGE, each - i < 50 ? each - i : 50, 100000 * (k + 1) + i);
                yield();
            }
            for (int i = 0; i < each; i += 50) {
                if (wrong(m + i * PAGE, each - i < 50 ? each - i : 50, 100000 * (k + 1) + i)) return 1;
                yield();
            }
            return 0;
        }
    }
    c = code_of(kid[0]);
    int c2 = code_of(kid[1]);
    puts("swap: two processes at once, more than the memory together: "); putd(c); puts(" and "); putd(c2); puts("\n");
    check(c == 0 && c2 == 0);

    /* 一個一直寫同一頁，另一個繞著全部的記憶體走。兩顆 CPU 時，那一頁會在它正在寫的時候被搬走（Step 42）：一筆都不能少 */
    int *stop = (int *)mmap(-1, PAGE, MAP_SHARED);
    if ((pid = fork()) == 0) {
        volatile int *hit = (int *)mmap(-1, PAGE, 0);
        int mine = 0, lost = 0;
        while (!*(volatile int *)stop) {
            (*hit)++;
            lost |= *hit != ++mine;
        }
        return lost;
    }
    n = room() + 100;
    p = (char *)mmap(-1, n * PAGE, 0);
    for (int i = 0; i < 3; i++) fill(p, n, i);
    *stop = 1;
    c = code_of(pid);
    bad = wrong(p, n, 2);
    puts("swap: a page written all the time while others push it out: "); putd(c); puts(" lost, "); putd(bad); puts(" wrong\n");
    check(c == 0 && bad == 0);
    munmap((int)p);

    /* 兩個用 pipe 傳東西，緩衝區輪流用 60 頁；第三個把大家的頁一直擠出去（Step 43）：
     * pipe 的讀寫不拿大鎖，抄到一半的那一頁不能被搬走，睡醒之後那一頁也可能已經不在了 */
    *stop = 0;
    int way[2];
    pipe(way);
    if ((kid[0] = fork()) == 0) {
        char *m = (char *)mmap(-1, 60 * PAGE, 0);
        close(way[0]);
        for (int i = 0; !*(volatile int *)stop || i % 60; i++) {
            int *w = page(m, i % 60);
            for (int k = 0; k < 128; k++) w[k] = i * 128 + k;
            if (write(way[1], (char *)w, 512) != 512) return 1;
        }
        return 0;
    }
    if ((kid[1] = fork()) == 0) {
        char *m = (char *)mmap(-1, 60 * PAGE, 0);
        close(way[1]);
        for (int i = 0, got = 0, r; ; i++, got = 0) {
            int *w = page(m, i % 60);
            while (got < 512 && (r = read(way[0], (char *)w + got, 512 - got)) > 0) got += r;
            if (got == 0) return i % 60 != 0;
            for (int k = 0; k < 128; k++) if (w[k] != i * 128 + k) return 2;
        }
    }
    close(way[0]);
    close(way[1]);
    n = room() + 60;
    p = (char *)mmap(-1, n * PAGE, 0);
    for (int i = 0; i < 3; i++) fill(p, n, i);
    *stop = 1;
    c = code_of(kid[0]);
    c2 = code_of(kid[1]);
    bad = wrong(p, n, 2);
    puts("swap: a pipe between two programs while others push them out: "); putd(c); puts(" and "); putd(c2); puts(", "); putd(bad); puts(" wrong\n");
    check(c == 0 && c2 == 0 && bad == 0);
    munmap((int)p);
    munmap((int)stop);

    /* 用到滿：多一頁都不行，但是答應了的都要給得出來 */
    sysinfo(&now);
    int most = (int)(now.free_frames + now.swap_pages - now.swap_used - now.promised) - KEEP;
    int e = mmap(-1, (most + 1) * PAGE, 0);
    p = (char *)mmap(-1, most * PAGE, 0);
    int e2 = mmap(-1, PAGE, 0), e3 = fork();
    if (e3 == 0) return 0;
    if ((int)p > 0) fill(p, most, 1);
    bad = (int)p > 0 ? wrong(p, most, 1) : -1;
    puts("swap: one page too many: "); putd(e); puts("; all of it: "); putd(bad); puts(" wrong, then one more page: "); putd(e2); puts(", fork: "); putd(e3); puts("\n");
    check(e == -ENOMEM && bad == 0 && e2 == -ENOMEM && e3 == -ENOMEM);
    return ok ? 0 : 1;                          /* 結束時 swap 區是滿的：全部都要空出來 */
}
