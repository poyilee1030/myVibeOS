/* =============================================================================
 * two.c — 兩份一樣的計算：一份接一份，再兩份同時（Step 42）
 * =============================================================================
 *  不碰 kernel，只算。只有一顆 CPU 時兩種做法一樣久；兩顆時，同時跑大約省一半。
 *  再讓比 CPU 多一個的死迴圈一起跑：每一個都要輪流讓出來，不能有人一直佔著一顆。
 *  結束碼 0 = 同時跑至少快了四分之一（主機很忙的時候省不到一半），也沒有人佔著不放。
 * ========================================================================== */
#include "ulib.h"

#define MAX_KIDS 6                       /* 行程表只有 8 格 */

static unsigned now(void) {
    struct sysinfo s;
    sysinfo(&s);
    return s.ticks;
}

static unsigned work(unsigned n) {
    unsigned x = 1;
    while (n--) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
    }
    return x;
}

static unsigned answer;

static int start(unsigned n) {
    int pid = fork();
    if (pid == 0) exit(work(n) != answer);
    return pid;
}

static int done(int pid) {
    int code = -1;
    wait(pid, &code);
    return code;
}

/* 沒有人佔著不放：每隔一下看一次 ps，每一個都要至少有一次是在排隊（ready）*/
static int shared_fairly(void) {
    static struct psent list[16];
    int pid[MAX_KIDS], waited = 0, kids;
    struct sysinfo s;
    sysinfo(&s);
    kids = (int)s.cpus + 1;
    if (kids > MAX_KIDS) return 1;           /* 開不了比 CPU 還多的行程，看不出來 */
    for (int k = 0; k < kids; k++) {
        if ((pid[k] = fork()) == 0) for (;;) { }
    }
    for (int i = 0; i < 40 && waited != (1 << kids) - 1; i++) {
        sleep(70);                           /* 時間片是 50 ms：不是它的倍數，才不會每次都看到同一個樣子 */
        int n = ps(list, 16);
        for (int j = 0; j < n; j++) {
            for (int k = 0; k < kids; k++) waited |= (list[j].pid == (unsigned)pid[k] && list[j].cpu < 0) << k;
        }
    }
    for (int k = 0; k < kids; k++) {
        kill(pid[k], SIGKILL);
        done(pid[k]);
    }
    int ok = waited == (1 << kids) - 1;
    puts(ok ? "two: one busy program more than there are CPUs: they take turns\n" : "two: one busy program more than there are CPUs: one of them NEVER let go\n");
    return ok;
}

int main(void) {
    unsigned n = 1000000, t0, apart, together;
    do {                                     /* 先找出這台機器要算幾圈才夠久：0.2 秒以上 */
        n *= 2;
        t0 = now();
        answer = work(n);
    } while (now() - t0 < 20);
    for (int tries = 0; tries < 5; tries++) {
        t0 = now();
        int bad = done(start(n));
        bad |= done(start(n));
        apart = now() - t0;
        t0 = now();
        int a = start(n), b = start(n);
        bad |= done(a);
        bad |= done(b);
        together = now() - t0;
        puts("two: one after another "); putd((int)apart); puts(" ticks, at the same time "); putd((int)together); puts(" ticks\n");
        if (bad) {
            puts("two: WRONG answer\n");
            return 2;
        }
        if (together * 4 < apart * 3) return !shared_fairly();
    }
    puts("two: not faster (is there only one CPU?)\n");
    return 1;
}
