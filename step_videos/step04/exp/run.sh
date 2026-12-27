#!/bin/bash
# 在 repo 根目錄跑。查證 Step 4 的幾句話
cd "$(git rev-parse --show-toplevel)"; export PATH="$HOME/opt/cross/bin:$PATH" LC_ALL=C; T=$(mktemp -d); X=$PWD
git archive 8400964 boot kernel Makefile | tar x -C $T; cd $T; make >/dev/null 2>&1
echo '== kernel.o 的 section（有 ALLOC 的，objcopy -O binary 才會放進去）'
i686-elf-objdump -h build/kernel.o | grep -A1 -E '\.(comment|eh_frame|text|rodata)' | grep -vE '^--'
echo "== 原本的 stage2.bin：$(i686-elf-objcopy -O binary build/stage2.elf a.bin; stat -c%s a.bin) bytes"
sed -i '/DISCARD/d' boot/stage2.ld; make build/stage2.elf >/dev/null 2>&1; i686-elf-objcopy -O binary build/stage2.elf b.bin
echo "== 拿掉 /DISCARD/：$(stat -c%s b.bin) bytes；映像裡找得到 GCC 版本字串嗎：$(grep -c 'GCC: (GNU)' b.bin)"
i686-elf-objdump -h build/stage2.elf | grep -E '^ +[0-9]+ '
echo '== -std=c99 編得過 __asm__ 嗎'
i686-elf-gcc -std=c99 -ffreestanding -O2 -Wall -Wextra -c -o c99.o kernel/kernel.c && echo 編得過
echo '== caller 的堆疊帳'
i686-elf-gcc -ffreestanding -O2 -c -o cd.o $X/docs/examples/step04/cdecl.c; i686-elf-objdump -d --no-show-raw-insn cd.o | sed -n '/<caller>/,$p'
rm -r $T
