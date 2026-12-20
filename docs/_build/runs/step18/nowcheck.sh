# setup: make
# timeout: 90
# ---
sed -i 's|if (!user_range_ok(udst, len, 1)) {|if (!user_range_ok(udst, len, 0)) {   /* 實驗：往使用者寫也不查 PG_WRITE */|' kernel/uaccess.c
grep -q '實驗' kernel/uaccess.c || { echo 'sed 沒有改到 uaccess.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: uaccess' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
grep -a -A7 '^\[test\] user pages' build/x.log | tr -d '\r'
git checkout kernel/uaccess.c
