#!/bin/bash
# 在 repo 根目錄跑。教材說 Step 1 剩下的空間放不下「切換到 protected mode 的程式」：量 Step 3 的 stage2 用了多少，再做一個 512 bytes 就切過去的開機磁區
cd "$(git rev-parse --show-toplevel)"; X=step_videos/step01/exp; T=$(mktemp -d); C=b07b008
echo "== Step 3（$C）的 stage2：各段落的位址"
git show $C:boot/stage2.S > $T/stage2.S; as --32 -o $T/s2.o $T/stage2.S; nm -n $T/s2.o | cut -c5-
echo '== pm512.S：在 512 bytes 裡開 A20、載 GDT、進 32-bit，寫一個字到 VGA'
as --32 -o $T/pm.o $X/pm512.S && ld -m elf_i386 -Ttext=0x7c00 -o $T/pm.elf $T/pm.o 2>/dev/null; objcopy -O binary -j .text $T/pm.elf $T/pm.bin
echo "檔案 $(stat -c%s $T/pm.bin) bytes，程式與 GDT 用掉 $((0x$(nm $T/pm.elf | awk '/ end$/{print $1}') - 0x7c00)) bytes"
(sleep 2; printf 'info registers\nxp /4xb 0xb8000\nquit\n') | timeout 8 qemu-system-x86_64 -drive format=raw,file=$T/pm.bin -display none -monitor stdio 2>&1 | grep -aE '^(CS|CR0)|b8000:'
rm -r $T
