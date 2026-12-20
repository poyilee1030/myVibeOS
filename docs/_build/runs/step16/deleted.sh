# setup: make
# timeout: 90
# ---
sed -i -e '/0xE5：刪除了/d' -e '/0x08 卷標/d' kernel/fat.c
grep -q '0xE5：刪除了' kernel/fat.c && { echo 'sed 沒有改到 fat.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: syscall' > build/x.expect
scripts/qemu-check.sh -t 12 -l build/x.log build/x.expect | head -n 1
grep -a '^\[test\] root directory' build/x.log | tr -d '\r' | cat -v
git checkout kernel/fat.c
