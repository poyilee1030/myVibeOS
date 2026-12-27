#!/bin/bash
# Step 9 的實驗：64-bit 除法要不要 libgcc、acpi=1 是誰填的。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); W=$(mktemp -d); git -C "$R" archive af1e44d | tar x -C "$W"; cd "$W"
P=boot
echo '== pmm.c：top >> 12 改成 top / 4096'
sed -i 's|(uint32_t)(top >> 12)|(uint32_t)(top / 4096)|' kernel/pmm.c; grep -c 'top / 4096' kernel/pmm.c
make 2>&1 | grep -E 'udivdi3|^Built build/stage2|rror' ; i686-elf-nm build/pmm.o | grep -c udivdi3
echo '== 改成 top / total_frames（除以變數）'
sed -i 's|top / 4096|top / total_frames|' kernel/pmm.c
make 2>&1 | grep -oE 'undefined reference to .*'
sed -i 's|top / total_frames|top >> 12|' kernel/pmm.c
q(){ (sleep 3; printf 'xp /6xw 0x508\nquit\n') | timeout 15 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log -monitor stdio 2>&1 | grep -aE '^0+5[0-9a-f]+: 0x'; grep -aE '^pmm: [0-9]' s.log; }
echo '== stage2.S：預先填 5，不是 1'
sed -i 's|movl    \$1, %es:20(%di)|movl    $5, %es:20(%di)|' boot/stage2.S; make >/dev/null 2>&1; q
echo '== stage2.S：預先填 0'
sed -i 's|movl    \$5, %es:20(%di)|movl    $0, %es:20(%di)|' boot/stage2.S; make >/dev/null 2>&1; q
rm -rf "$W"
