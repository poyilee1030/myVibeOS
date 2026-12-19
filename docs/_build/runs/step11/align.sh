# timeout: 60
# ---
sed -i 's|^    uint32_t need = round_up(size, HEAP_ALIGN);$|    uint32_t need = round_up(size, 4);  /* 實驗：只對齊 4 */|' kernel/heap.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -E '^\[test\] kmalloc 10, 100|^\[test\] (PASS|FAIL): heap' build/serial.log
git checkout kernel/heap.c
