# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/signal.c'
s = open(p).read()
for old in ('    r->cs = 0x1B; ', '    r->ss = r->ds', '    r->eflags = (r->eflags'):
    assert old in s
    s = s.replace(old, '    // 實驗：框架裡是什麼就用什麼' + old)
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: signal' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^signal: sigreturn/,/FAIL/p'
git checkout kernel/signal.c
