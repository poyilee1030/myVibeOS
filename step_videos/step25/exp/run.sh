#!/bin/bash
# Step 25 的實驗（真的 i686-elf-gcc）：在借用別人 CR3 的時候睡、在中斷 handler 裡睡、殺掉睡著的 task 卻沒從 queue 拿掉。
# 用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 0bceea9 | tar x -C $T/o
b(){ cp -r $T/o $T/w$1; cd $T/w$1; }
run(){ make 2>&1 | grep -E 'rror' ; { sleep 10; for k in "$@"; do case $k in @*) sleep ${k#@};; *) echo "sendkey $k"; sleep .15;; esac; done; sleep 2; echo quit; } | timeout 60 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
sh_(){ sed -n '/^vibeOS> /,$p' s.txt | head -${1:-4} | cut -c1-110; }
AO="a r g s spc o n e ret"; UP="u p t i m e ret"
elf(){ python3 - "$1" <<'P'
import sys
p='kernel/elf.c'; s=open(p).read(); o="    for (uint32_t i = 0; i < h.phnum && ok; i++) {\n        const struct elf_phdr *p = &ph[i];\n        if (p->type != PT_LOAD || p->memsz == 0 || p->filesz == 0) continue;\n"
assert o in s; s=s.replace(o,"    if (task_current()->pid) task_sleep(3);   /* CR3 是新程式的，在這裡睡著 */\n"+o,1); open(p,'w').write(s)
if sys.argv[1]=='nowp':
    import glob,re
    for f in glob.glob('kernel/*.c')+glob.glob('boot/*.S')+glob.glob('kernel/*.S'):
        s=open(f).read()
        if '0x00010000' in s or '1u << 16' in s or 'CR0_WP' in s: print('WP 在',f)
P
}
( b 1; elf wp; run $AO; grep -a -B2 -A1 -m1 '^#PF.*kernel): not handled' s.txt | cut -c1-110; tail -n 1 s.txt ) > $T/1 2>&1 &
( b 6; elf wp; sed -i 's/^    cr0 |= CR0_WP;//' kernel/paging.c; run $AO; sed -n '/^elf: SPAWN.ELF/,$p' s.txt | head -7 | cut -c1-110 ) > $T/6 2>&1 &
( b 2; sed -i 's|^    ticks++;|    ticks++;\n    static int once; if (ticks > 1100 \&\& !once) { once = 1; vga_write("IRQ0: sleeping in the handler\\n"); task_sleep(5); vga_write("IRQ0: awake\\n"); }|; 0,/#include "io.h"/s||#include "io.h"\n#include "vga.h"|' kernel/pit.c; run @2 $UP; sed -n '/^init: started/,$p' s.txt ) > $T/2 2>&1 &
( b 3; sed -i 's|^    head++; .*|&\n    if (sc == 0x2C) { vga_write("[IRQ1: sleeping]"); task_sleep(100); vga_write("[IRQ1: awake]"); }|; 0,/#include "io.h"/s||#include "io.h"\n#include "vga.h"\n#include "task.h"|' kernel/keyboard.c; run a b z c d e @2 f g; sh_ 4 ) > $T/3 2>&1 &
( b 4; run a b z c d e @2 f g; sh_ 4 ) > $T/4 2>&1 &
( b 5; sed -i 's|^            wait_remove(t); .*||' kernel/task.c; run; grep -a -A3 '^\[test\] producer' s.txt | cut -c1-110; tail -n 1 s.txt | cut -c1-110 ) > $T/5 2>&1 &
wait
echo '== CR3 是別人的時候睡著'; cat $T/1; echo '== 同上，關掉 CR0.WP'; cat $T/6; echo '== 在 IRQ0 的 handler 裡睡'; cat $T/2; echo; echo '== 在 IRQ1 的 handler 裡睡一秒（按 z 的時候），打 abzcde、再打 fg'; cat $T/3; echo; echo '== 原本'; cat $T/4; echo; echo '== 殺掉睡著的，沒有從 queue 拿掉'; cat $T/5
rm -rf $T
