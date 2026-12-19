# timeout: 60
# ---
sed -i 's|^    ok &= (blocks == 1 \&\& free_bytes == PAGE_SIZE - 16);$|&  { void *q = kmalloc(4000); uint32_t bl, fb, pg; heap_report(\&bl, \&fb, \&pg); vga_write("[frag] kmalloc 4000 -> "); print_hex32((uint32_t)q); vga_write(", heap pages "); print_dec(pg); vga_putchar(10); kfree(q); }|' kernel/kernel.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -E '^\[test\] free all|^\[frag\]|^\[test\] (PASS|FAIL): heap' build/serial.log
sed -i 's|^        merge_with_next(b);$|        (void)0;  // 實驗：不和後面合併|; s|^        merge_with_next(b->prev);$|        (void)0;  // 實驗：不和前面合併|' kernel/heap.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -E '^\[test\] free all|^\[frag\]|^\[test\] (PASS|FAIL): heap' build/serial.log
git checkout kernel/kernel.c kernel/heap.c
