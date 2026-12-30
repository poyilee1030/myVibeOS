# setup: make
# timeout: 90
# ---
sed -i 's/total = unused = SLOTS;/return;/' kernel/swap.c   # 有這塊硬碟，但是不用
git diff --stat kernel/swap.c
make > /dev/null 2>&1
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -m 8 -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | grep '^swap:'
git checkout kernel/
