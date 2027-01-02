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
static volatile int done;
static int writer(void *arg) { (void)arg; while (!stop) { page[0][0]++; done++; } return 0; }
static int split(void *arg) {
    static volatile int *go;
    int me = (int)(long)arg, pid = 0;
    if (!me) go = (volatile int *)(long)mmap(-1, 4096, MAP_SHARED);
    for (int round = 1; round <= 40; round++) {
        meet(me);
        if (!me) {
            go[0] = 0;
            pid = fork();
            if (pid == 0) { while (!go[0]) sleep(10); exit(0); }
        }
        for (int i = 0; i < 4; i++) {
            (void)page[i][0];
            meet(me);
            if (!me) page[i][0] = round;
            meet(me);
            if (me) lost += page[i][0] != round;
        }
        if (!me) { go[0] = 1; wait(pid, 0); }
    }
    return 0;
}
int main(void) {
    touch_all();
    fresh();
    struct thread *t = thread_start(writer, 0);
    int changed = 0, code;
    for (int i = 0; i < 20; i++) {
        int pid = fork();
        if (pid == 0) { int was = page[0][0]; sleep(20); exit(was != page[0][0]); }
        wait(pid, &code);
        changed += code != 0;
    }
    stop = 1;
    thread_end(t, 0);
    puts("fork: "); putd(changed); puts(" of 20 children saw the parent write\n");
    both(split);
    puts("copy-on-write: "); putd(lost); puts(" of 160 writes are not seen by the other thread\n");
    int pid = fork();
    if (pid == 0) {
        stop = 0;
        thread_start(writer, 0);
        sleep(30);
        munmap((int)(long)page[0]);
        int from = done;
        for (volatile int i = 0; i < 1000000; i++) { }
        puts("munmap: after it, the other thread wrote there "); putd(done - from); puts(" more times\n");
        exit(0);
    }
    wait(pid, &code);
    return 0;
}
C
echo 'build/loop.elf: build/user_thread.o' >> Makefile
python3 - <<'PY'
s = open('kernel/vm.c').read()
old = 'if (vm_busy(vm)) task_stop(vm); '
assert s.count(old) == 1
open('kernel/vm.c', 'w').write(s.replace(old, ''))      # 實驗：munmap 不通知別顆
s = open('kernel/vm.c').read()
old = '    if (vm_busy(from)) task_stop(from);\n'
assert s.count(old) == 1
open('kernel/vm.c', 'w').write(s.replace(old, ''))      # 實驗：fork 不通知別顆
s = open('kernel/paging.c').read()
old = '        task_stop(vm);\n        stop = 1;'
assert s.count(old) == 1
open('kernel/paging.c', 'w').write(s.replace(old, '        stop = 1;'))      # 實驗：換頁框不通知別顆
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
