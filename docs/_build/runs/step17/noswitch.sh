# setup: make
# timeout: 90
# ---
sed -i 's|^    paging_switch(next->cr3);.*|    /* 實驗：換 task 時不換 CR3 */|' kernel/task.c
grep -q '實驗' kernel/task.c || { echo 'sed 沒有改到 task.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: fat' > build/x.expect
scripts/qemu-check.sh -t 12 -l build/x.log build/x.expect | head -n 1
grep -a -A8 '^elf: HELLO.ELF' build/x.log | tr -d '\r'
git checkout kernel/task.c
