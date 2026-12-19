# timeout: 60
# ---
sed -i 's|^#define HEAP_ALIGN   16 |#define HEAP_ALIGN   4  |' kernel/heap.h
sed -i 's|(HEAP_ALIGN - 1)) == 0;|15) == 0;  /* 實驗：仍然檢查 16 */|' kernel/kernel.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -E '^\[test\] kmalloc 10, 100|^\[test\] (PASS|FAIL): heap' build/serial.log
git checkout kernel/heap.h kernel/kernel.c
