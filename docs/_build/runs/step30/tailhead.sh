# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/e1000.c'
s = open(p).read()
old = 'reg_write(RDT, NRX - 1);'
assert old in s
open(p, 'w').write(s.replace(old, 'reg_write(RDT, 0);'))   # 實驗：tail = head
PY
make > /dev/null 2>&1
echo '[test] PASS: e1000' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^.test. e1000:/,/e1000$/p'
git checkout kernel/
