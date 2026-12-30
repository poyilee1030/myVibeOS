# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/e1000.c'
s = open(p).read()
old = '            d->status = 0;             /* 清掉 DD'
assert old in s
open(p, 'w').write(s.replace(old, '            // d->status = 0;          /* 清掉 DD'))   # 實驗：不清 DD
PY
make > /dev/null 2>&1
echo '[test] PASS: e1000' > build/x.expect
scripts/qemu-check.sh -t 25 -k tests/pmm-high.keys -p build/x.pcap -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | sed -n '/^.test. e1000:/,/e1000$/p'
python3 scripts/pcap-check.py build/x.pcap
git checkout kernel/
