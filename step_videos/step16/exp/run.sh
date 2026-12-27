#!/bin/bash
# Step 16 的實驗（真的 i686-elf-gcc）：偏移繞回、cluster 從 0 算、不截到檔案大小、奇偶錯時的 cat、多放一個檔案。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 8ff0cd4 | tar x -C $T/o
b(){ cp -r $T/o $T/$1; cd $T/$1; }
keys(){ echo 'sleep 5'; python3 -c "
import sys
for c in sys.argv[1]: print('sendkey '+{'^':'ret',' ':'spc','.':'dot'}.get(c,c))
print('sleep 1')" "$1"; }
q(){ make 2>&1 | grep -E 'rror|^mkfat: [A-Z]'; keys "$1" > k; echo shell: > e; scripts/qemu-check.sh -t 22 -k k -l log e >/dev/null; }
( b zero; sed -i 's/data_start + (uint32_t)(c - 2) \* spc/data_start + (uint32_t)c * spc/' kernel/fat.c; q 'cat readme.txt^' ; grep -a -E '^\[test\] read N' log | cat -v | cut -c1-60; sed -n '/cat readme/,$p' log | cat -v | cut -c1-60 | head -3 ) > $T/1 2>&1 &
( b size; sed -i 's/^    if (len > f->size - off) len = f->size - off;.*$//' kernel/fat.c; q 'cat readme.txt^'; sed -n '/cat readme/,$p' log | tr -d '\r' | cat -v | sed -E 's/(\^@){10,}/<很多個 0>/' | cut -c1-90 | head -5 ) > $T/2 2>&1 &
( b par; sed -i 's|^    return (n & 1) ? (uint16_t)(w >> 4) : (uint16_t)(w & 0x0FFF);$|    return (uint16_t)(w \& 0x0FFF);|' kernel/fat.c; q 'cat notes.txt^'; sed -n '/cat notes/,$p' log | tr -d '\r' | tail -4 ) > $T/3 2>&1 &
( b more; head -c 600 /dev/zero | tr '\0' a > fs/A.TXT; make 2>/dev/null | grep '^mkfat: [A-Z]' ) > $T/4 2>&1 &
( b wrap; python3 - <<'P'
p='boot/boot.S'; s=open(p).read()
# 目的地改推偏移：段固定，BX × 512 加到 dap_off
s=s.replace("    movw    %dx, dap_seg\n","    movw    %dx, dap_seg\n    movw    off, %di\n    movw    %di, dap_off\n",1)
s=s.replace("    shlw    $5, %bx ","    shlw    $9, %bx ",1).replace("    addw    %bx, %dx            /* 目的地的段往前推 */","    addw    %bx, off",1)
s=s.replace("read_lba:\n","read_lba:\n    movw    $0, off\n",1)
s=s.replace("retry_count:","off: .word 0\nretry_count:",1)
open(p,'w').write(s)
P
grep -n 'dap_off\|dap_seg:' boot/boot.S | head -5; q '^'; grep -a -E '^(ramdisk|fat|\[test\] FAIL)' log | head -4 ) > $T/5 2>&1 &
wait
echo '== cluster 從 0 算起'; cat $T/1; echo '== 不截到檔案大小：cat readme.txt'; cat $T/2; echo '== 奇數項也取低 12 位：cat notes.txt 的最後'; cat $T/3; echo '== fs/ 多放一個 600 bytes 的 A.TXT'; cat $T/4; echo '== 目的地改推偏移'; cat $T/5
rm -rf $T
