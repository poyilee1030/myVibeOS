# setup: make
# timeout: 90
# ---
sed -i 's|^        if (p->vaddr < USER_SPACE_START \|\| end < p->vaddr \|\| end > USER_STACK_PAGE) {|        if (0) {   /* 實驗：不檢查段的位址 */|' kernel/elf.c
grep -q '實驗' kernel/elf.c || { echo 'sed 沒有改到 elf.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: fat' > build/x.expect
scripts/qemu-check.sh -t 12 -l build/x.log build/x.expect | head -n 1
grep -a -E 'EVIL|: elf$' build/x.log | tr -d '\r'
git checkout kernel/elf.c
