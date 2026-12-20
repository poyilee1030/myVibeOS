# setup: make
# timeout: 90
# ---
sed -i 's|&& procs\[i\].parent == me) {|) {   /* 實驗：誰都可以 wait 誰 */|' kernel/process.c
grep -q '實驗' kernel/process.c || { echo 'sed 沒有改到 process.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: spawn' > build/x.expect
scripts/qemu-check.sh -t 20 -l build/x.log build/x.expect | head -n 1
grep -a -E '^spawn' build/x.log | tail -n 3 | tr -d '\r'
git checkout kernel/process.c
