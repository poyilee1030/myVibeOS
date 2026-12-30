# setup: make
# timeout: 90
# ---
sed -i 's/if (st\[j\] & PG_SWAPPED) {/if (0) {/' kernel/paging.c   # P = 0 就當成沒有這一頁
git diff --stat kernel/paging.c
make > /dev/null 2>&1
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -m 8 -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | grep '^swap: fork with'
git checkout kernel/
