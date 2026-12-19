# timeout: 60
# ---
sed -i 's|^    uint8_t \*c = kmalloc(32);$|&  for (int i = 0; i < 20; i++) a[i] = 0x58;  /* 實驗：a 只要了 10 bytes，寫 20 */|' kernel/kernel.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
sed -n '/^\[test\] kmalloc 10, 100/,/^\[test\] free all/p' build/serial.log
grep -a -E '^\[test\] (PASS|FAIL): heap' build/serial.log
git checkout kernel/kernel.c
