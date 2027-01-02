# setup: make
# timeout: 200
# ---
cat > user/loop.c <<'C'
#include "ulib.h"
#define N 1000000
static volatile int n, here;
static struct mutex m;
static void meet(void) { __sync_fetch_and_add(&here, 1); while (here < 2) { } }
static int bare(void *arg)   { (void)arg; meet(); for (int i = 0; i < N; i++) n++; return 0; }
static int locked(void *arg) { (void)arg; meet(); for (int i = 0; i < N; i++) { mutex_lock(&m); n++; mutex_unlock(&m); } return 0; }

static void five(const char *what, int (*fn)(void *)) {
    unsigned from = now_ms();
    puts(what);
    for (int i = 0; i < 5; i++) {
        n = here = 0;
        struct thread *t = thread_start(fn, 0);
        fn(0);
        thread_end(t, 0);
        puts(" "); putd(n);
    }
    puts("; "); putd((int)(now_ms() - from) / 10); puts(" ticks\n");
}
int main(void) { five("no lock: ", bare); five("a mutex: ", locked); return 0; }
C
echo 'build/loop.elf: build/user_thread.o build/user_lock.o' >> Makefile
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter loop' 'waitfor a mutex: ' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 90 -n none -c 2 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> loop/,/^a mutex/p'
git checkout -q user/ Makefile
