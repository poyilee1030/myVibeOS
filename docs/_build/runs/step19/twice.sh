# setup: make
# timeout: 90
# ---
sed -i 's|^    t->files\[fd\] = 0; .*|    /* 實驗：關檔時不清掉表格 */|' kernel/file.c
grep -q '實驗' kernel/file.c || { echo 'sed 沒有改到 file.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: files' > build/x.expect
scripts/qemu-check.sh -t 16 -l build/x.log build/x.expect | head -n 1
sed -n '/^files: open three/,/^\[test\] FILES.ELF (pid/p' build/x.log | tr -d '\r'
git checkout kernel/file.c
