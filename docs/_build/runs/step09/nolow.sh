# timeout: 60
# ---
sed -i 's|^    for (uint32_t f = 0; f < LOW_RESERVED / PAGE_SIZE && f < total_frames; f++) {|    for (uint32_t f = 0; f < 0; f++) {  // 實驗：不保留第一個 1 MB|' kernel/pmm.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -E '^pmm: [0-9]|^\[test\]' build/serial.log
git checkout kernel/pmm.c
