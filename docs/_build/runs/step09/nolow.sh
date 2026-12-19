# timeout: 60
# ---
sed -i 's/^    if (lo < LOW_RESERVED) {$/    if (0) {  \/\/ 實驗：不保留第一個 1 MB/' kernel/pmm.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -E '^pmm: [0-9]|^\[test\]' build/serial.log
git checkout kernel/pmm.c
