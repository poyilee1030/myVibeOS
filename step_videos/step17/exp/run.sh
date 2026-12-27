#!/bin/bash
# Step 17 的實驗（真的 i686-elf-gcc）：進入點也改掉的壞 ELF、不清 .bss、不收回、兩段共用一頁、數頁框。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 931c0c8 | tar x -C $T/o
b(){ cp -r $T/o $T/$1; cd $T/$1; }
q(){ make 2>&1 | grep rror; timeout 10 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
nochk='s|^        if (p->vaddr < USER_SPACE_START .*{$|        if (0) {|'
( b evil; sed -i "$nochk" kernel/elf.c; python3 - <<'P'
p='scripts/badelf.py'; s=open(p).read(); print(s.count('0x00100000'))
P
cat >> scripts/badelf.py <<'P'
import struct, sys
if sys.argv[1] == "vaddr":                      # 實驗：進入點也一起改到那一段裡
    d = bytearray(open(sys.argv[3], "rb").read()); struct.pack_into("<I", d, 24, 0x00100000); open(sys.argv[3], "wb").write(d)
P
q; grep -a 'EVIL.ELF' s.txt | tail -2 ) > $T/1 2>&1 &
( b bss; sed -i 's|^        for (uint32_t k = 0; k < PAGE_SIZE / 4; k++) w\[k\] = 0;$|        (void)w;|' kernel/elf.c; q; grep -a -E 'bss is not|^\[test\] copy|: elf$' s.txt ) > $T/2 2>&1 &
dirty(){ python3 - <<'P'
p='kernel/pmm.c'; s=open(p).read(); a=s.index("int pmm_free_frame("); k=s.index("    frame_clear(f);",a)
s=s[:k]+"    if (addr < 0x400000) for (uint32_t i = 0; i < 1024; i++) ((volatile uint32_t *)addr)[i] = 0xAAAAAAAAu;  /* 實驗：還回來的頁弄髒 */\n"+s[k:]; open(p,'w').write(s)
P
}
nozero='s|^        for (uint32_t k = 0; k < PAGE_SIZE / 4; k++) w\[k\] = 0;$|        (void)w;|'
( b d1; dirty; sed -i "$nozero" kernel/elf.c; q; grep -a -E 'bss is not|^\[test\] copy|: elf$' s.txt ) > $T/6 2>&1 &
( b d2; dirty; q; grep -a -E 'bss is not|^\[test\] copy|: elf$' s.txt ) > $T/7 2>&1 &
( b leak; sed -i 's|^    pd_destroy(procs\[slot\].cr3);.*$||' kernel/process.c; q; grep -a -E '^\[test\] free frames after|: elf$' s.txt ) > $T/3 2>&1 &
( b same; sed -i 's|^    \. = ALIGN(0x1000);$|    . = 0x40000F00;|' user/elf.ld; q; i686-elf-readelf -l build/counter.elf | grep LOAD; grep -a -E '^\[test\] copy|: elf$' s.txt ) > $T/4 2>&1 &
( b cnt; python3 - <<'P'
p='kernel/process.c'; s=open(p).read()
s=s.replace("    uint32_t pd = slot < 0 ? 0 : pd_create();","    uint32_t before = pmm_free_count();\n    uint32_t pd = slot < 0 ? 0 : pd_create();",1)
s=s.replace('    vga_write("elf: ");\n','    vga_write("[frames] "); vga_write(f.name); vga_write(" used "); print_dec(before - pmm_free_count()); vga_putchar(10);\n    vga_write("elf: ");\n',1)
s=s.replace('#include "vga.h"','#include "vga.h"\n#include "pmm.h"',1); open(p,'w').write(s)
P
q; grep -a '^\[frames\]' s.txt | sort -u ) > $T/5 2>&1 &
wait
echo '== 拿掉段位址的檢查，EVIL.ELF 的進入點也改到 0x00100000'; tail -n +2 $T/1; echo '== 新配的頁不清 0'; cat $T/2; echo '== 還回來的頁先弄髒（填 0xAA），再不清 0'; cat $T/6; echo '== 還回來的頁弄髒，有清 0（原本的程式）'; cat $T/7; echo '== process_wait 不 pd_destroy'; cat $T/3; echo '== data 段放在 0x40000F00（和 text 同一頁）'; cat $T/4; echo '== 載入時用掉幾個頁框'; cat $T/5
rm -rf $T
