# timeout: 60
# ---
sed -i 's|^    pmm_init(); .*$|    __asm__ volatile ("int $0x15");  // 實驗：在 protected mode 呼叫 BIOS 的 E820|' kernel/kernel.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -A1 '^EXC' build/serial.log
git checkout kernel/kernel.c
