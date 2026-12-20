# setup: make
# timeout: 90
# ---
sed -i 's|^    return (n & 1) ? (uint16_t)(w >> 4) : (uint16_t)(w & 0x0FFF);$|    return (uint16_t)(w \& 0x0FFF);   /* 實驗：不分奇偶，一律取低 12 位 */|' kernel/fat.c
grep -q '實驗' kernel/fat.c || { echo 'sed 沒有改到 fat.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: syscall' > build/x.expect
scripts/qemu-check.sh -t 12 -l build/x.log build/x.expect | head -n 1
grep -a -E '^\[test\] (NOTES|read N)|: fat' build/x.log | tr -d '\r' | cat -v
git checkout kernel/fat.c
