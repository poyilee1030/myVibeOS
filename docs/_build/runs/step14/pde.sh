# setup: make
# timeout: 90
# ---
sed -i 's|^    page_directory\[PD_INDEX(virt)\] \|= (flags \& PG_USER);$|    /* 實驗：PDE 不開 PG_USER */|' kernel/paging.c
grep -q '實驗' kernel/paging.c || { echo 'sed 沒有改到 paging.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: user mode' > build/x.expect
scripts/qemu-check.sh -t 8 -l build/x.log build/x.expect | head -n 1
grep -a -A4 '^\[test\] user program' build/x.log
git checkout kernel/paging.c
