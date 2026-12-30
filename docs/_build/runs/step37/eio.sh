# setup: make
# timeout: 90
# ---
sed -i 's/} else if (found == -2) {/} else if (0) {/' kernel/file.c   # 讀不出目錄，就當成沒有這個檔
git diff --stat kernel/file.c
make > /dev/null 2>&1
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | grep -a "opening for append"
git checkout kernel/
