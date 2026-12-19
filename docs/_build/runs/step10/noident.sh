# timeout: 60
# ---
sed -i 's|^        if (map_page(a, a, PG_WRITE) != 0) {$|        if (0) {  // 實驗：不做一對一映射|' kernel/paging.c
make > /dev/null 2>&1
timeout 5 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log -no-reboot -d int,cpu_reset -D build/qemu.log > /dev/null 2>&1
tail -n 2 build/serial.log
grep -a -E 'check_exception|Triple fault' build/qemu.log
git checkout kernel/paging.c
