# setup: make
# timeout: 90
# ---
sed -i 's|^    tss_set_kernel_stack(next->kstack_top);.*$|    /* 實驗：不更新 esp0 */|' kernel/task.c
grep -q '實驗' kernel/task.c || { echo 'sed 沒有改到 task.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: user mode' > build/x.expect
scripts/qemu-check.sh -t 8 -l build/x.log build/x.expect | head -n 1
grep -a -A6 '^\[test\] user program' build/x.log | head -n 8
git checkout kernel/task.c
