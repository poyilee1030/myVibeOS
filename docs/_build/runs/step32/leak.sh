# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/socket.c'
s = open(p).read()
old = '    *link = s->next;\n    flush(s);\n'
assert old in s
open(p, 'w').write(s.replace(old, '    *link = s->next;\n'))   # 實驗：關掉時忘了佇列裡還有封包
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | sed -n '/^sock: a child/p;/^.test. SOCK/p'
git checkout kernel/
