# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = '    if (s->flags & TCP_RST) {\n        return;                        /* 兩邊互相說'
assert s.count(old) == 1
s = s.replace(old, '    if (0) {                           /* 實驗：收到 RST 也回一個 RST */\n        return;                        /* 兩邊互相說')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
scripts/qemu-check.sh -t 25 -p build/x.pcap -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^.test. tcp/,/PASS: tcp/p' | head -3
python3 - <<'PY'
import sys
sys.path.insert(0, 'scripts')
from importlib import import_module
m = import_module('pcap-check')
s = [x for x in m.tcp_segments(m.packets('build/x.pcap'))[1] if x[2] == '10.0.2.77']
print('10.0.2.77:', sum(x[1] for x in s), 'RST from us,', sum(not x[1] for x in s), 'from QEMU, in', round(s[-1][0] - s[0][0], 1), 'seconds')
PY
git checkout -q kernel/
