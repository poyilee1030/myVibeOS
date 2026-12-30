# setup: make
# timeout: 90
# ---
sed -i 's/if (e == 0 \&\& flags) e = vm_fault(vm, v, 1);/;/' kernel/vm.c   # 共用的頁也等碰到才配
git diff --stat kernel/vm.c
make > /dev/null 2>&1
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -t 50 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | grep '^mmap: shared'
git checkout kernel/
