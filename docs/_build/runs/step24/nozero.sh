# setup: make
# timeout: 60
# ---
sed -i 's|        for (uint32_t i = 0; i < PAGE_SIZE / 4; i++) w\[i\] = 0;|        (void)w;   /* 實驗：新的頁不清 0 */|' kernel/process.c
make > /dev/null 2>&1
echo '[test] PASS: user heap' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | grep -a -E '^heap: sbrk\(3|^\[test\] HEAP.ELF \(pid'
git checkout kernel/process.c
