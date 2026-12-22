# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/signal.c'
s = open(p).read()
old = '            wait_remove(t);\n            task_ready(t);\n'
assert old in s
open(p, 'w').write(s.replace(old, '            /* 實驗：只記位元，不叫醒 */\n'))
PY
make > /dev/null 2>&1
echo '[test] PASS: signal' > build/x.expect
scripts/qemu-check.sh -t 16 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^signal: a loop/,$p'
git checkout kernel/signal.c
