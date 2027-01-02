# setup: make
# timeout: 200
# ---
cat > user/loop.c <<'C'
#include "ulib.h"
#define ITEMS 50000
static struct mutex m;
static struct cond not_empty, not_full;
static int in, out, empty, careful;

static int consumer(void *arg) {
    (void)arg;
    for (;;) {
        mutex_lock(&m);
        if (careful) { while (in == out) cond_wait(&not_empty, &m); }
        else if (in == out) cond_wait(&not_empty, &m);
        if (in == out) empty++;                    /* 醒來了，可是沒有東西 */
        else out++;
        int done = out >= ITEMS;
        cond_signal(&not_full);
        mutex_unlock(&m);
        if (done) return 0;
    }
}
static void run(const char *what) {
    struct thread *t[2];
    in = out = empty = 0;
    for (int i = 0; i < 2; i++) t[i] = thread_start(consumer, 0);
    for (int i = 0; i < ITEMS + 2; i++) {
        mutex_lock(&m);
        while (in - out == 4) cond_wait(&not_full, &m);
        in++;
        cond_signal(&not_empty);
        mutex_unlock(&m);
    }
    for (int i = 0; i < 2; i++) thread_end(t[i], 0);
    puts(what); putd(empty); puts(" times awake with nothing to take\n");
}
int main(void) { run("if:    "); careful = 1; run("while: "); return 0; }
C
echo 'build/loop.elf: build/user_thread.o build/user_lock.o' >> Makefile
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter loop' 'waitfor while: ' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 90 -n none -c 4 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> loop/,/^while/p'
git checkout -q user/ Makefile
