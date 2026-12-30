# setup: make
# timeout: 90
# ---
sed -i '/if (f->append) mutex_.*lock(&append_lock);/d' kernel/file.c   # 只靠每一段自己拿的 fat_lock
git diff --stat kernel/file.c
make > /dev/null 2>&1
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | grep '^mmap: two processes append'
git checkout kernel/
