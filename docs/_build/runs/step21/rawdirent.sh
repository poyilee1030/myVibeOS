# setup: make
# timeout: 90
# ---
sed -i 's|^    if (copy_to_user(r->ecx, &d, sizeof d) != 0) {|    if (copy_to_user(r->ecx, \&f, sizeof f) != 0) {  /* 實驗：把 kernel 的 struct fat_file 原樣抄出去 */|' kernel/syscall.c
grep -q '實驗' kernel/syscall.c || { echo 'sed 沒有改到 syscall.c'; exit 1; }
make > /dev/null 2>&1
printf 'sleep 4\nsendkey l\nsendkey s\nsendkey ret\nsleep 2\n' > build/x.keys
echo '  NOTES.TXT     1600' > build/x.expect
scripts/qemu-check.sh -t 20 -k build/x.keys -l build/x.log build/x.expect | head -n 1
sed -n '/^vibeOS> ls/,$p' build/x.log | tr -d '\r' | head -n 14
git checkout kernel/syscall.c
