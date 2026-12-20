# setup: make
# timeout: 90
# ---
sed -i 's|^        vga_write("; starting a new one\\n");|        vga_write("; starting a new one\\n"); for (;;) { __asm__ volatile ("hlt"); }  /* 實驗：其實不再啟動 */|' kernel/init.c
grep -q '實驗' kernel/init.c || { echo 'sed 沒有改到 init.c'; exit 1; }
make > /dev/null 2>&1
printf 'sleep 4\nsendkey e\nsendkey x\nsendkey i\nsendkey t\nsendkey ret\nsleep 1\nsendkey e\nsendkey c\nsendkey h\nsendkey o\nsendkey spc\nsendkey a\nsendkey g\nsendkey a\nsendkey i\nsendkey n\nsendkey ret\nsleep 2\n' > build/x.keys
echo 'vibeOS> echo again' > build/x.expect
scripts/qemu-check.sh -t 20 -k build/x.keys -l build/x.log build/x.expect | head -n 1
tail -n 3 build/x.log | tr -d '\r'
git checkout kernel/init.c
