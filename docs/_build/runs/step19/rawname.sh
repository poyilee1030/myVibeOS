# setup: make
# timeout: 90
# ---
sed -i 's|^    int n = copy_str_from_user(name, r->ebx, sizeof name);|    return file_open(task_current(), (const char *)r->ebx);   /* 實驗：直接用使用者的指標當檔名 */\n    int n = 0;|' kernel/syscall.c
grep -q '實驗' kernel/syscall.c || { echo 'sed 沒有改到 syscall.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: files' > build/x.expect
scripts/qemu-check.sh -t 16 -l build/x.log build/x.expect | head -n 1
grep -a -E '^files: open\((kernel|"(nosuch|averylong))' build/x.log | tr -d '\r'
git checkout kernel/syscall.c
