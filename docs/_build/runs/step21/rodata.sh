# setup: make
# timeout: 90
# ---
sed -i 's|^static char line\[LINE_MAX + 1\];|static char line[LINE_MAX + 1] __attribute__((section(".rodata.line")));  /* 實驗：放進唯讀的段 */|' user/shell.c
grep -q '實驗' user/shell.c || { echo 'sed 沒有改到 shell.c'; exit 1; }
make > /dev/null 2>&1
printf 'sleep 4\nsendkey l\nsendkey s\nsendkey ret\nsleep 3\n' > build/x.keys
echo '11 files' > build/x.expect
scripts/qemu-check.sh -t 20 -k build/x.keys -l build/x.log build/x.expect | head -n 1
sed -n '/^init: started/,$p' build/x.log | tr -d '\r' | head -n 12
git checkout user/shell.c
