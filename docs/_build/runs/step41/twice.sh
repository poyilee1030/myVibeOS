# setup: make
# timeout: 120
# ---
sed -i 's/^    call    klock_exit .*/    nop/' kernel/isr_stubs.S            # 回 ring 3 之前忘了放
git diff --stat kernel/isr_stubs.S
make > /dev/null 2>&1
scripts/qemu-check.sh -n none -t 20 -l build/x.log tests/slow-disk.expect > /dev/null       # 只有一顆 CPU 也看得到
tr -d '\r' < build/x.log | tail -2
git checkout kernel/
