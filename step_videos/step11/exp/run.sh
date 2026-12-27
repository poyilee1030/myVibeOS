#!/bin/bash
# Step 11 的實驗：11.10 節標「推論」的兩條。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); W=$(mktemp -d); git -C "$R" archive 073909c | tar x -C "$W"; cd "$W"; cp -r kernel kernel.org
q(){ make 2>&1 | grep -E 'rror'; timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log >/dev/null 2>&1; sed -n '/^\[test\] kmalloc 10, 100/,/^\[test\] [PF].*heap/p' s.log | tr -d '\r'; rm -rf kernel; cp -r kernel.org kernel; make clean >/dev/null; }
echo '== split 之後不更新後一塊的 prev'
sed -i 's|^        after->prev = rest; .*$|        (void)after;|' kernel/heap.c; q
echo '== heap 長大時只推 heap_end，不映射'
sed -i 's|^        if (map_page(heap_end, frame, PG_WRITE) != 0) {$|        if (heap_end != HEAP_START \&\& frame) { heap_end += PAGE_SIZE; continue; }\n&|' kernel/heap.c; q; grep -a -m1 '^EXC' s.log
echo '== HEAP_ALIGN 改成 4'
sed -i 's|^#define HEAP_ALIGN   16 |#define HEAP_ALIGN   4  |' kernel/heap.h; sed -i 's|(HEAP_ALIGN - 1)) == 0;|15) == 0;|' kernel/kernel.c; q
rm -rf "$W"
