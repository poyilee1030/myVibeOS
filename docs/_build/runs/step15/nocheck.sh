# setup: make
# timeout: 90
# ---
sed -i 's|^    if (!user_range_ok(buf, len)) {$|    if (0) {   /* 實驗：不檢查使用者的指標 */|' kernel/syscall.c
grep -q '實驗' kernel/syscall.c || { echo 'sed 沒有改到 syscall.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: syscall' > build/x.expect
scripts/qemu-check.sh -t 8 -l build/x.log build/x.expect | head -n 1
grep -a -A6 '^hello from ring 3' build/x.log | head -n 7 | tr -d '\r' | cat -v
git checkout kernel/syscall.c
