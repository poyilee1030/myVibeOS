# timeout: 60
# ---
sed -i 's|map_page(0xC0000000u, frame, PG_WRITE) != 0|map_page(0xC0000000u, frame, 0) != 0  /* 實驗：唯讀 */|' kernel/kernel.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -A1 '^\[test\] map' build/serial.log | head -n 1
sed -i 's#^    cr0 |= 0x80000000u;$#    cr0 |= 0x80000000u | 0x10000u;  // 實驗：再開 CR0.WP#' kernel/paging.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -E '^paging: CR3|^#PF|^EXC' build/serial.log
git checkout kernel/kernel.c kernel/paging.c
