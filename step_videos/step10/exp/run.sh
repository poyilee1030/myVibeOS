#!/bin/bash
# Step 10 的實驗：新的 page table 沒清 0。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); W=$(mktemp -d); git -C "$R" archive e4cfd88 | tar x -C "$W"; cd "$W"
q(){ make 2>&1 | grep -E 'rror'; timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log >/dev/null 2>&1; grep -a -A1 '^\[junk\]' s.log | head -2; }
make >/dev/null 2>&1; timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log >/dev/null 2>&1
echo '== 原本的程式：kernel 結束的位址、bitmap 的位址'; i686-elf-nm build/stage2.elf | grep __kernel_end; grep -a '^pmm: bitmap' s.log
# 多加一行：讀一個從來沒有映射過的位址 0xC0005000（和 0xC0000000 同一張 page table）
sed -i 's|^    /\* ② 同一個頁框的第二個虛擬位址（別名）\*/$|&\n    vga_write("[junk] read 0xc0005000 (never mapped): "); print_hex32(*(volatile uint32_t *)0xC0005000u); vga_putchar(10);|' kernel/kernel.c
# 假裝這一頁上一個使用者留下的內容：每 4 bytes 都是 0x00102003（bit 0 是 1）
sed -i 's|^    zero_page(pt);$|    for (uint32_t i = 0; i < 1024; i++) ((uint32_t *)pt)[i] = 0x00102003u;\n    zero_page(pt);|' kernel/paging.c
echo '== 上一個使用者留下資料，有清 0（原本的程式）'; q
sed -i '/0x00102003u;$/{n;d}' kernel/paging.c
echo '== 上一個使用者留下資料，沒有清 0'; q
rm -rf "$W"
