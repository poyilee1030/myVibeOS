# timeout: 100
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = '(ahead && !keep(c, seq, seq + n))'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, 'ahead'))   # 實驗：後面先到的都丟掉
PY
make tcp-test 2>&1 | grep -A1 FAIL | grep -v 'FAIL: ' | grep -v '^--'
git checkout -q kernel/
