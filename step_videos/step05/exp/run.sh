#!/bin/bash
# 在 repo 根目錄跑。io.h 的 volatile 到底保護了誰：分別拿掉 outb、inb 的 volatile，用 -O2 編，看 out / in 還在不在
cd "$(git rev-parse --show-toplevel)"; export PATH="$HOME/opt/cross/bin:$PATH" LC_ALL=C; T=$(mktemp -d)
git archive c49dd25 | tar x -C $T; cd $T; F="-std=gnu99 -ffreestanding -O2 -c"
cnt(){ echo "$1：vga.o 的 out $(i686-elf-objdump -d v.o | grep -cw out) 條，serial.o 的 out $(i686-elf-objdump -d s.o | grep -cw out) 條、in $(i686-elf-objdump -d s.o | grep -cw in) 條"; }
b(){ i686-elf-gcc $F -o v.o kernel/vga.c; i686-elf-gcc $F -o s.o kernel/serial.c; }
b; cnt '原本'
cp kernel/io.h io.bak; sed -i 's/__asm__ volatile ("outb/__asm__ ("outb/' kernel/io.h; b; cnt 'outb 沒有 volatile'
cp io.bak kernel/io.h; sed -i 's/__asm__ volatile ("inb/__asm__ ("inb/' kernel/io.h; b; cnt 'inb 沒有 volatile'
echo '== inb 沒有 volatile 時的等待迴圈（serial_putchar 的開頭）'; i686-elf-objdump -d --no-show-raw-insn s.o | sed -n '/<serial_putchar>:/,$p' | head -24
rm -r $T
