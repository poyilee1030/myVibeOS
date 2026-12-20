# setup: make
# timeout: 90
# ---
sed -i 's|^    uint32_t pd = slot < 0 ? 0 : pd_create();|    static uint32_t shared_pd;   /* 實驗：所有行程共用一份 page directory */\n    uint32_t pd = slot < 0 ? 0 : shared_pd ? shared_pd : (shared_pd = pd_create());|' kernel/process.c
sed -i 's|^    pd_destroy(procs\[slot\].cr3);.*|    /* 實驗：共用的那一份不能還 */|' kernel/process.c
grep -c '實驗' kernel/process.c
make > /dev/null 2>&1
echo 'PASS: fat' > build/x.expect
scripts/qemu-check.sh -t 12 -l build/x.log build/x.expect | head -n 1
grep -a -E '^counter|^\[test\] copy' build/x.log | tr -d '\r'
git checkout kernel/process.c
