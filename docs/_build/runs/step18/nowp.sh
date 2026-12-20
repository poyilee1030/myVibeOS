# setup: make
# timeout: 90
# ---
sed -i 's#^    cr0 |= CR0_WP;#    /* 實驗：不開 CR0.WP */#' kernel/paging.c
grep -q '實驗' kernel/paging.c || { echo 'sed 沒有改到 paging.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: uaccess' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
grep -a -E 'CR0.WP|directly|: uaccess' build/x.log | tr -d '\r'
git checkout kernel/paging.c
