# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/socket.c'
s = open(p).read()
old = '    struct socket *s = find(kind, local);\n    if (!s'
assert old in s
s = s.replace(old, '    struct socket *s = all;                                  /* 實驗：不看識別碼，只看位址 */\n    while (s && s->peer != peer) s = s->next;\n    (void)local;\n    if (!s')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
scripts/qemu-check.sh -t 90 -k tests/pmm-high.keys -p build/x.pcap -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | sed -n '/^sock: two sockets/p;/^sock: two proc/p'
python3 scripts/pcap-check.py build/x.pcap | sed -n 1p
git checkout kernel/
