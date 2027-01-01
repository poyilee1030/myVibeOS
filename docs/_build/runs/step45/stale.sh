# timeout: 100
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = 'uint32_t left = c->rcv_nxt - (uint32_t)c->ended - c->rcv_read;'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, 'uint32_t left = have;'))   # 實驗：用準備頁之前看到的
PY
make tcp-test 2>&1 | grep FAIL
git checkout -q kernel/
