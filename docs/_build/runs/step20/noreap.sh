# setup: make
# timeout: 90
# ---
sed -i 's|^        process_reap_orphans();          /\* pid 0 收孤兒.*|        /* 實驗：pid 0 不收孤兒 */|' kernel/kernel.c
grep -q '實驗' kernel/kernel.c || { echo 'sed 沒有改到 kernel.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: spawn' > build/x.expect
scripts/qemu-check.sh -t 20 -l build/x.log build/x.expect | head -n 1
grep -a -E 'SPAWN.ELF (\(|and)|: spawn$' build/x.log | tr -d '\r'
git checkout kernel/kernel.c
