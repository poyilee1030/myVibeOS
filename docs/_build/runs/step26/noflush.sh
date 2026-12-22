# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/paging.c'
s = open(p).read()
old = '    if (read_cr3() == from) {  '
assert old in s
open(p, 'w').write(s.replace(old, '    if (0) {   /* 實驗：不清 TLB */'))
PY
make > /dev/null 2>&1
echo '[test] PASS: fork' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^\[test\] cow: all/,$p' | head -n 10
git checkout kernel/paging.c
