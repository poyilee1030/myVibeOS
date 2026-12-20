# setup: make
# timeout: 90
# ---
sed -i 's|^    file_close_all(current);.*|    /* 實驗：結束時不關檔 */|; s|^            file_close_all(t);.*|            /* 實驗 */|' kernel/task.c
grep -c '實驗' kernel/task.c
make > /dev/null 2>&1
echo 'PASS: files' > build/x.expect
scripts/qemu-check.sh -t 16 -l build/x.log build/x.expect | head -n 1
grep -a -E '^\[test\].*FILES|: files$' build/x.log | tr -d '\r'
git checkout kernel/task.c
