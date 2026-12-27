#!/bin/bash
# Step 14 的實驗（真的 i686-elf-gcc）：esp0 不更新、忘了 ltr、eflags 的 IF、useresp、ring 3 單步。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 16e09c3 | tar x -C $T/o
b(){ cp -r $T/o $T/$1; cd $T/$1; }
ch(){ diff -rq $T/o/kernel kernel >/dev/null && diff -rq $T/o/user user >/dev/null && echo 沒改到; }
q(){ ch; make 2>&1 | grep rror; timeout $1 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log $2 >/dev/null 2>&1; sed -n '/^\[test\] user program/,/user mode$/p' s.log | tr -d '\r' | head -${3:-7}; }
( b esp0; sed -i 's|^    tss_set_kernel_stack(next->kstack_top);.*$||' kernel/task.c; q 7 > $T/1 ) &
( b ltr; python3 - <<'P'
p='kernel/gdt.c'; s=open(p).read(); a=s.index('"1:\\n\\t"'); e=s.index(': : "m"(gdtp)',a)
s=s[:a]+'"1:\\n\\t"\n        : : "m"(gdtp)'+s[e+len(': : "m"(gdtp)'):]; open(p,'w').write(s)
P
ch; make >/dev/null 2>&1; timeout 7 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log 2>&1 | grep -a -E 'fatal|^EIP|^TR' > q.txt; sed -n '/^\[test\] user program/,$p' s.log > $T/2; cat q.txt >> $T/2 ) &
( b noorl; sed -i '/orl \$0x200, (%esp)/d' kernel/gdt.c; q 7 "" 12 | grep -E 'preempt|PASS|FAIL|never' > $T/3 ) &
( b clrif; sed -i 's|"orl $0x200, (%esp)\\n\\t"|"andl $0xFFFFFDFF, (%esp)\\n\\t"|' kernel/gdt.c; ch; make >/dev/null 2>&1; (sleep 5; echo info registers; echo quit) | timeout 9 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log -monitor stdio 2>/dev/null | grep -aoE 'EIP=[0-9a-f]* EFL=[0-9a-f]* .*CPL=[0-9]' > $T/4; tail -1 s.log >> $T/4 ) &
( b tf; python3 - <<'P'
p='user/ring3.S'; s=open(p).read(); s=s.replace("2:  cli","2:  pushfl\n    orl $0x100, (%esp)\n    popfl\n    nop") if "2:  cli" in s else s
import re
if "popfl" not in s: s=re.sub(r"\n    cli[^\n]*","\n    pushfl\n    orl $0x100, (%esp)\n    popfl\n    nop",s,1)
open(p,'w').write(s)
P
q 7 "" 12 > $T/5 ) &
( b uesp; sed -i 's|^        vga_write(", err ");$|        vga_write(", useresp "); print_hex32(r->useresp);\n&|' kernel/isr.c; q 7 "" 12 | grep useresp > $T/6 ) &
wait
echo '== 不更新 esp0'; cat $T/1; echo '== 拿掉 ltr'; cat $T/2; echo '== enter_user 拿掉 orl $0x200'; cat $T/3
echo '== enter_user 把 IF 清成 0，5 秒後看 CPU'; cat $T/4; echo '== ring 3 把 TF 打開（popfl），單步例外 #DB'; cat $T/5; echo '== ring 3 進來時 CPU 推的 useresp'; cat $T/6
rm -rf $T
