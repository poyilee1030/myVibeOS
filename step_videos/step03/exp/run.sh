#!/bin/bash
# 在 repo 根目錄跑。拿掉 far jump 之後，CPU 到底走到哪裡才 #GP：用 QEMU 的 -singlestep 紀錄每一條指令的 EIP
cd "$(git rev-parse --show-toplevel)"; T=$(mktemp -d)
git archive b07b008 boot Makefile | tar x -C $T; cd $T
sed -i '/ljmp    \$CODE_SEL, \$protected_mode_entry/d' boot/stage2.S; make >/dev/null 2>&1
echo '== 拿掉 ljmp 之後的符號'; nm -n build/stage2.elf | grep -vE ' a '
timeout 8 qemu-system-x86_64 -accel tcg,one-insn-per-tb=on -drive format=raw,file=build/os.img -display none -no-reboot -d int,cpu_reset,in_asm -D log >/dev/null 2>&1
L=$(grep -n 'v=0d' log | tail -1 | cut -d: -f1)
echo '== enable_a20 的 ret 之後，CPU 跑到哪裡'; head -$L log | grep -E '^0x' | grep -A3 -E '^0x00007e25' | tail -4
echo '== 例外那條指令的 bytes（開機後的記憶體）'; (sleep 1; printf 'xp /2xb 0x7c00\nquit\n') | timeout 5 qemu-system-x86_64 -drive format=raw,file=build/boot.bin -display none -monitor stdio 2>&1 | grep ': 0x'
echo '== 例外當時'; sed -n "$L,$((L+12))p" log
rm -r $T
