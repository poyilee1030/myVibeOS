# timeout: 100
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = 'c->snd_wnd < c->cwnd ? c->snd_wnd : c->cwnd, room'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, 'c->snd_wnd, room'))   # 實驗：對方放得下多少就送多少
PY
make tcp-test 2>&1 | grep -A1 FAIL
git checkout -q kernel/
