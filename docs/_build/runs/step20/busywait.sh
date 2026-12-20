# setup: make
# timeout: 90
# ---
sed -i 's|^        __asm__ volatile ("sti; hlt; cli");.*|        /* 實驗：關著中斷空轉，不 sti、不 hlt */|' kernel/syscall.c
grep -q '實驗' kernel/syscall.c || { echo 'sed 沒有改到 syscall.c'; exit 1; }
make > /dev/null 2>&1
printf 'sleep 4\nsendkey r\nsendkey u\nsendkey n\nsendkey spc\nsendkey e\nsendkey c\nsendkey h\nsendkey o\nsendkey l\nsendkey i\nsendkey n\nsendkey e\nsendkey ret\nsleep 1\nsendkey h\nsendkey i\nsendkey ret\nsleep 2\nsendkey u\nsendkey p\nsendkey t\nsendkey i\nsendkey m\nsendkey e\nsendkey ret\nsleep 2\n' > build/x.keys
echo 'echoline exited' > build/x.expect
scripts/qemu-check.sh -t 20 -k build/x.keys -l build/x.log build/x.expect | head -n 1
tail -n 3 build/x.log | tr -d '\r'
git checkout kernel/syscall.c
