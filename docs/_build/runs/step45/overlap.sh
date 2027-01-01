# timeout: 100
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = 'take(c, s->data + had, len)'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, 'take(c, s->data, len)'))   # 實驗：沒有跳過收過的那一截
PY
make tcp-test 2>&1 | grep FAIL
git checkout -q kernel/
