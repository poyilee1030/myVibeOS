/* =============================================================================
 * two.c — 兩份一樣的計算：一份接一份，再兩份同時（Step 42）
 * =============================================================================
 *  不碰 kernel，只算。只有一顆 CPU 時兩種做法一樣久；兩顆時，同時跑大約省一半。
 *  結束碼 0 = 同時跑至少快了四分之一（主機很忙的時候省不到一半）。
 * ========================================================================== */
#include "ulib.h"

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

int main(void) {
    unsigned n = 1000000, t0, apart, together;
    do {                                     /* 先找出這台機器要算幾圈才夠久：0.2 秒以上 */
        n *= 2;
        t0 = now();
        answer = work(n);
    } while (now() - t0 < 20);
    for (int tries = 0; tries < 3; tries++) {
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
        if (together * 4 < apart * 3) return 0;
    }
    puts("two: not faster (is there only one CPU?)\n");
    return 1;
}
