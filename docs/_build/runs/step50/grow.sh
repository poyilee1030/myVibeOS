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
static int got[2][200];
static int grow(void *arg) {
    int me = (int)(long)arg;
    meet(me);
    for (int i = 0; i < 200; i++) got[me][i] = sbrk(4096);
    return 0;
}
int main(void) {
    touch_all();
    both(grow);
    for (int i = 0; i < 200; i++) for (int j = 0; j < 200; j++) lost += got[0][i] == got[1][j];
    puts("400 blocks: "); putd(lost); puts(" given to both\n");
    return 0;
}
C
echo 'build/loop.elf: build/user_thread.o' >> Makefile
python3 - <<'PY'
s = open('kernel/vm.c').read()
old = 'int same = h->end == old;'
assert s.count(old) == 1
open('kernel/vm.c', 'w').write(s.replace(old, 'int same = 1;'))      # 實驗：長 heap 不再看一次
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
