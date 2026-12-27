#!/bin/bash
# 在 repo 根目錄跑。① iret 換成 ret 之後，暫存器 dump 的 esp 有沒有變、leave 有沒有執行到；② 分別拿掉兩個 packed
cd "$(git rev-parse --show-toplevel)"; export PATH="$HOME/opt/cross/bin:$PATH" LC_ALL=C.UTF-8; T=$(mktemp -d)
new(){ rm -rf $T/w; mkdir $T/w; git archive 338e072 | tar x -C $T/w; cd $T/w; }
boot(){ make >/dev/null 2>&1; timeout 3 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -no-reboot -serial file:s.log "$@"; }
new; boot; echo '== iret（原本）'; grep -a 'esp=' s.log
cd - >/dev/null; new; sed -i 's/^    iret /    ret  /' kernel/isr_stubs.S; boot; echo '== 換成 ret'; grep -a 'esp=' s.log
L=$(i686-elf-objdump -d build/stage2.elf | awk '/<kernel_main>:/,/^$/' | awk '/leave/{sub(":","",$1);print $1}')
timeout 3 qemu-system-x86_64 -accel tcg,one-insn-per-tb=on -drive format=raw,file=build/os.img -display none -no-reboot -d in_asm -D i.log >/dev/null 2>&1
echo "kernel_main 的 leave 在 0x$L；執行過的次數：$(grep -c "^0x0000$L" i.log)"
cd - >/dev/null; new; python3 - <<'P'
import re; p='kernel/idt.c'; s=open(p).read(); a,b=s.split('struct idt_ptr {',1); a=a.replace('} __attribute__((packed));','};'); open(p,'w').write(a+'struct idt_ptr {'+b)
P
boot; echo '== 只拿掉 struct idt_entry 的 packed'; grep -a -E 'EXC|halted' s.log
cd - >/dev/null; new; python3 - <<'P'
p='kernel/idt.c'; s=open(p).read(); a,b=s.split('struct idt_ptr {',1); b=b.replace('} __attribute__((packed));','};',1); open(p,'w').write(a+'struct idt_ptr {'+b)
P
boot; echo '== 只拿掉 struct idt_ptr 的 packed'; grep -a -E 'EXC|halted|test 1' s.log
rm -r $T
