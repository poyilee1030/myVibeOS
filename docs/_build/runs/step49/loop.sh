# setup: make
# timeout: 200
# ---
cat > user/loop.c <<'C'
#include "ulib.h"

static int show(void *arg) { return *(int *)arg; }

int main(void) {
    struct thread *t[3];
    int saw[3];
    for (int i = 0; i < 3; i++) t[i] = thread_start(show, &i);
    for (int i = 0; i < 3; i++) thread_end(t[i], &saw[i]);
    puts("they saw");
    for (int i = 0; i < 3; i++) { puts(" "); putd(saw[i]); }
    puts("\n");
    return 0;
}
C
echo 'build/loop.elf: build/user_thread.o' >> Makefile
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter loop' 'waitfor they saw' 'waitfor vibeOS> ' quit > build/x.keys
echo '[test] PASS: threads' > build/x.expect
scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> loop/,/^they saw/p'
git checkout -q user/ Makefile
