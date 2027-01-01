# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/ip.c'
s = open(p).read()
old = '    if (dst == NET_IP && proto == IP_TCP) {'
assert s.count(old) == 1
s = s.replace(old, '    if (0) {                           /* 實驗：TCP 也當場交給接收的那一段 */')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
scripts/qemu-check.sh -t 20 -n none -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^tcp: before/,$p' | head -8
git checkout -q kernel/
