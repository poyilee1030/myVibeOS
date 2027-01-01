# timeout: 100
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = 'return c->snd_wnd ? c->snd_max : c->snd_una;'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, 'return c->snd_nxt;'))   # 實驗：ACK 也用 snd_nxt
PY
make tcp-test 2>&1 | grep -A1 FAIL | grep -v 'FAIL: ' | grep -v '^--'
git checkout -q kernel/
