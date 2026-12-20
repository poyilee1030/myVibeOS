# setup: make
# timeout: 90
# ---
sed -i 's|^    "pushl $0x1B\\n\\t"                /\* cs \*/$|    "pushl $0x18\\n\\t"                /* 實驗：RPL 0 */|' kernel/gdt.c
grep -q '實驗' kernel/gdt.c || { echo 'sed 沒有改到 gdt.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: user mode' > build/x.expect
scripts/qemu-check.sh -t 8 -l build/x.log build/x.expect | head -n 1
grep -a -A3 '^\[test\] user program' build/x.log
git checkout kernel/gdt.c
