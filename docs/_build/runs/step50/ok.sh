# setup: make
# timeout: 200
# ---
cat > user/loop.c <<'C'
#include "ulib.h"

static volatile int stop;
static int spin(void *arg) { (void)arg; while (!stop) { } return 0; }

int main(void) {
    static struct psent list[136];
    struct thread *t[2];
    for (int i = 0; i < 2; i++) t[i] = thread_start(spin, 0);
    sleep(300);
    int n = ps(list, 136);
    stop = 1;
    for (int i = 0; i < 2; i++) thread_end(t[i], 0);
    for (int i = 0; i < n; i++) {
        if (list[i].pid != (unsigned)getpid()) continue;
        puts("pid "); putd((int)list[i].pid); puts(", thread "); putd((int)list[i].tid); puts(", "); puts(list[i].state);
        if (list[i].cpu >= 0) { puts(" on CPU "); putd(list[i].cpu); }
        puts("\n");
    }
    puts("that is all\n");
    return 0;
}
C
echo 'build/loop.elf: build/user_thread.o' >> Makefile
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter loop' 'waitfor that is all' 'waitfor vibeOS> ' 'enter run races' 'waitfor races exited' 'waitfor vibeOS> ' quit > build/x.keys
echo '[test] PASS: parallel' > build/x.expect
scripts/qemu-check.sh -t 120 -n none -c 4 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> loop/,/^races exited/p' | grep -v '^#PF\|^ring 3 fault'
git checkout -q user/ Makefile
