# setup: make
# timeout: 200
# ---
cat > user/loop.c <<'C'
#include "ulib.h"
static volatile int here[2], lost, stop;
static volatile int *page[32];
static void meet(int me) { here[me]++; while (here[!me] < here[me]) { } }
static void fresh(void) {
    int at = mmap(-1, 32 * 4096, 0);
    for (int i = 0; i < 32; i++) page[i] = (volatile int *)(long)(at + i * 4096);
}
static void both(int (*fn)(void *)) {
    struct thread *t = thread_start(fn, (void *)1);
    fn(0);
    thread_end(t, 0);
}
static int ends[2], more[2];
static int swapper(void *arg) {
    char c;
    meet((int)(long)arg);
    if (!arg) { for (int i = 0; i < 2000; i++) dup2(more[0], ends[0]); stop = 1; }
    else while (!stop) lost += read(ends[0], &c, 0) == -EBADF;
    return 0;
}
int main(void) {
    touch_all();
    pipe(ends);
    pipe(more);
    both(swapper);
    puts("2000 times dup2: the other thread was told \"no such fd\" "); putd(lost); puts(" times\n");
    return 0;
}
C
echo 'build/loop.elf: build/user_thread.o' >> Makefile
python3 - <<'PY'
s = open('kernel/file.c').read()
old = '        f = swap_fd(t, to, f);'
assert s.count(old) == 1
open('kernel/file.c', 'w').write(s.replace(old, '        file_close(t, to);\n        race_window();\n        f = swap_fd(t, to, f);'))      # 實驗：先關再放，和以前一樣
s = open('kernel/kernel.c').read()
old = '        int slow_ok = run_checked("RACES.ELF");\n        race_spin = 0;\n'
assert s.count(old) == 1
open('kernel/kernel.c', 'w').write(s.replace(old, '        int slow_ok = 1;\n'))      # 實驗：開機時不跑 RACES.ELF，空隙之後一直都拉長
s = open('kernel/kernel.c').read()
old = 'run_checked("RACES.ELF") && slow_ok'
assert s.count(old) == 1
open('kernel/kernel.c', 'w').write(s.replace(old, 'slow_ok'))      # 實驗：同上
PY
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter loop' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 90 -n none -c 2 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> loop/,$p' | sed '$d'
git checkout -q kernel/ user/ Makefile
