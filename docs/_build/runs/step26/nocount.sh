# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/pmm.c'
s = open(p).read()
old = '    extra[f]++; '
assert old in s
open(p, 'w').write(s.replace(old, '    /* 實驗：不記人數 */ '))
PY
make > /dev/null 2>&1
echo '[test] PASS: fork' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^\[test\] cow: fork/,$p' | head -n 12
git checkout kernel/pmm.c
