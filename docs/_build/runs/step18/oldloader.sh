# setup: make
# timeout: 90
# ---
sed -i 's|p->vaddr + p->memsz, PG_USER \| PG_WRITE, &nl) != 0) {|p->vaddr + p->memsz, PG_USER \| ((p->flags \& PF_W) ? PG_WRITE : 0), \&nl) != 0) {   /* 實驗：一開始就映射成最後的權限 */|' kernel/elf.c
grep -q '實驗' kernel/elf.c || { echo 'sed 沒有改到 elf.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: syscall' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
grep -a -A6 '^syscall: int 0x80' build/x.log | tr -d '\r'
git checkout kernel/elf.c
