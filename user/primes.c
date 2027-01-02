/* =============================================================================
 * primes.c — PRIMES.ELF：數 N 以內的質數，一條做一次，好幾條再做一次（Step 51）
 * =============================================================================
 *  工作怎麼分：前後各半的話，後半的數字比較大、比較慢，前半那條做完就在等。所以切成很多小段，誰有空誰去拿下一段。
 *  拿一段是一條原子指令。每一條自己數自己的，最後才加起來：每數到一個就去搶同一個變數的話，兩條比一條還慢。
 *  用法：primes [N [shared]]；shared = 故意每數到一個就搶一次同一個變數
 * ========================================================================== */
#include "ulib.h"

#define STEP 500
static int limit = 2000000;
static volatile int next;
static int share;                                     /* 1 = 故意每數到一個就搶一次（給人看有多慢）*/
static volatile int together;

static int is_prime(int n) {
    for (int d = 3; d * d <= n; d += 2) if (n % d == 0) return 0;
    return 1;
}

static int count(void *arg) {
    int mine = 0;                                     /* 在自己的堆疊上，所以也不會和別條擠在同一條快取線 */
    (void)arg;
    for (;;) {
        int from = __sync_fetch_and_add(&next, STEP);
        if (from >= limit) return mine;
        for (int n = from | 1; n < from + STEP && n < limit; n += 2) {
            if (n > 1 && is_prime(n)) { if (share) __sync_fetch_and_add(&together, 1); else mine++; }
        }
    }
}

static unsigned ticks(void) { struct sysinfo s; sysinfo(&s); return s.ticks; }

static int run(int threads, unsigned *took) {
    struct thread *t[4];
    int sum = limit > 2;                              /* 2 是唯一的偶數，上面只看奇數 */
    next = together = 0;
    unsigned from = ticks();
    for (int i = 1; i < threads; i++) t[i] = thread_start(count, 0);
    sum += count(0);
    for (int i = 1; i < threads; i++) { int v = 0; if (t[i]) thread_end(t[i], &v); sum += v; }
    *took = ticks() - from;
    return sum + together;
}

int main(int argc, char **argv) {
    struct sysinfo s;
    sysinfo(&s);
    if (argc > 1) for (limit = 0; *argv[1] >= '0' && *argv[1] <= '9' && limit < 100000000; argv[1]++) limit = limit * 10 + *argv[1] - '0';
    share = argc > 2;
    unsigned one, took;
    int all = run(1, &one), bad = 0;
    puts("primes: "); putd(all); puts(" below "); putd(limit); puts("; 1 thread took "); putd((int)one); puts(" ticks\n");
    for (int n = 2; n <= 4; n *= 2) {
        int got = run(n, &took);
        puts("primes: "); putd(n); puts(" threads took "); putd((int)took); puts(" ticks");
        puts(got == all ? ", the same answer\n" : ", a DIFFERENT answer\n");
        bad |= got != all;
        if (n == 2 && s.cpus > 1 && argc < 2) {
            int fast = took * 10 <= one * 7;
            for (int tries = 0; !fast && tries < 5; tries++) {   /* 主機忙的話，兩顆 CPU 沒有真的同時跑：再比一次 */
                run(1, &one);
                run(2, &took);
                fast = took * 10 <= one * 7;
            }
            puts(fast ? "primes: two threads on two CPUs are much faster\n" : "primes: two threads are NOT much faster\n");
            bad |= !fast;
        }
    }
    return bad;
}
