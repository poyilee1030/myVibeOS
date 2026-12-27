#!/bin/bash
# Step 13 的實驗：heap 不上鎖的競態、在自己的堆疊上釋放自己、時間片改成 1。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive ad2ebd7 | tar x -C $T/o
b(){ cp -r $T/o $T/$1; cd $T/$1; }
q(){ make 2>&1 | grep rror; timeout $1 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
# 兩個 task 一直 kmalloc、填、檢查、kfree，跑 300 個 tick（3 秒）；最後走一遍 heap
race(){ python3 - <<'P'
p='kernel/kernel.c'; s=open(p).read()
s=s.replace("static int tasks_selftest(void) {","""static volatile uint32_t rounds, stolen;
static void churn(uint8_t me) {
    for (uint32_t n = 1; n < 0xFFFFFF; n++) {
        uint32_t size = 16 + (n * 48) % 500;
        volatile uint8_t *p = kmalloc(size);
        if (!p) continue;
        for (uint32_t i = 0; i < size; i++) p[i] = me;
        for (uint32_t i = 0; i < size; i++) if (p[i] != me) { stolen++; break; }
        kfree((void *)p);
        rounds++;
    }
}
static void task_e(void) { churn(0x45); }
static void task_f(void) { churn(0x46); }
static int tasks_selftest(void) {
    {
        task_create("E", task_e); task_create("F", task_f);
        uint32_t t0 = pit_ticks(); while (pit_ticks() - t0 < 300) { }
        __asm__ volatile ("cli");
        uint32_t bl, fb, pg; int w = heap_report(&bl, &fb, &pg);
        vga_write("[race] "); print_dec(rounds); vga_write(" rounds, data overwritten by the other task: "); print_dec(stolen);
        vga_write(w == 0 ? ", heap ok\\n" : ", heap CORRUPTED\\n");
        for (;;) __asm__ volatile ("hlt");
    }""",1)
open(p,'w').write(s)
P
}
nolock='s|^    uint32_t flags = irq_save();$|    uint32_t flags = 0; (void)flags;|; s|^    irq_restore(flags);$||'
( b lock;  race; q 9; grep -a '^\[race\]\|^EXC' s.txt | head -3 > $T/lock.out ) &
for k in 1 2 3; do ( b nolock$k; race; python3 - <<'P'
p='kernel/heap.c'; s=open(p).read(); a=s.index("void *kmalloc("); e=s.index("int heap_walk(",a)
m=s[a:e].replace("uint32_t flags = irq_save();","").replace("irq_restore(flags);",""); open(p,'w').write(s[:a]+m+s[e:])
P
q 9; sed -n '/^tasks:/,$p' s.txt | grep -a '^kfree\|^kmalloc\|^\[race\]\|^EXC\|^#PF' | head -4 > $T/nolock$k.out ) & done
( b self; sed -i 's|^    current->state = TASK_ZOMBIE;$|    kfree(current->stack);  /* 實驗 */\n&|' kernel/task.c; sed -i 's|^    kfree(current->stack);  /\* 實驗 \*/$|&\n    current->stack = 0;|' kernel/task.c; q 6; sed -n '/^tasks:/,$p' s.txt | grep -a 'yield order\|after reaping\|: tasks\|^EXC\|^kfree' > $T/self.out ) &
( b slice; sed -i 's|^#define TASK_SLICE      5u|#define TASK_SLICE      1u|' kernel/task.h; python3 - <<'P'
p='kernel/kernel.c'; s=open(p).read()
s=s.replace("    ok &= (cc != 0 && cd != 0);\n","    ok &= (cc != 0 && cd != 0);\n    vga_write(\"[slice] C ran \"); print_dec(c->runs); vga_write(\", D ran \"); print_dec(d->runs); vga_putchar(10);\n",1); open(p,'w').write(s)
P
q 6; grep -a 'yield order\|preempt\|slice\]\|: tasks' s.txt > $T/slice.out ) &
wait
echo '== 有鎖：兩個 task 搶著 kmalloc / kfree，3 秒'; cat $T/lock.out
echo '== 沒有鎖（kmalloc / kfree 不關中斷）'; for k in 1 2 3; do echo "第 $k 次："; cat $T/nolock$k.out; done
echo '== task_exit 自己先 kfree 自己的堆疊（中斷關著）'; cat $T/self.out
echo '== TASK_SLICE 改成 1'; cat $T/slice.out
rm -rf $T
