# setup: make
# timeout: 90
# ---
sed -i 's|^    r->eax = (n < SYS_COUNT \&\& table\[n\]) ? (uint32_t)table\[n\](r) : (uint32_t)-ENOSYS;$|    if (n < SYS_COUNT \&\& table[n]) table[n](r);   /* 實驗：回傳值沒寫回 eax */|' kernel/syscall.c
grep -q '實驗' kernel/syscall.c || { echo 'sed 沒有改到 syscall.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: syscall' > build/x.expect
scripts/qemu-check.sh -t 8 -l build/x.log build/x.expect | head -n 1
grep -a -A8 '^hello from ring 3' build/x.log
git checkout kernel/syscall.c
