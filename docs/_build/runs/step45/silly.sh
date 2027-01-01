# setup: make
# timeout: 300
# ---
cat > build/try.sh <<'SH'
make > /dev/null 2>&1
python3 scripts/tcp-stub.py scripts/qemu-check.sh -t 90 -p build/x.pcap -k build/x.keys -l build/x.log build/x.expect > /dev/null
python3 - <<'PY'
import sys
sys.path.insert(0, 'scripts')
from importlib import import_module
m = import_module('pcap-check')
s = [x for x in m.tcp_segments(m.packets('build/x.pcap'))[1] if x[4] == 10087]
theirs = [len(x[9]) for x in s if not x[1] and x[9]]
print('they sent', len(theirs), 'packets of data, typical', sorted(theirs)[len(theirs) // 2], 'bytes; we answered with', sum(x[1] for x in s), 'packets')
PY
SH
python3 - <<'PY'
p = 'user/tcp.c'
s = open(p).read()
old = 'static char got[3000];'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, 'static char got[100]; '))          # 程式一次只讀 100 bytes
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('tcp data') + 'waitfor we read late\nwaitfor CLOSE\nquit\n')
open('build/x.expect', 'w').write('[test] PASS: socket\n')
PY
echo 'as it is:'; bash build/try.sh
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
for old, new in (('    if (edge - c->rcv_told >= MSS) {', '    if (c->peer != NET_IP || edge - c->rcv_told >= MSS) {   /* 實驗：空出幾個就說幾個 */'),
                 ('c->rcv_read + BUF - c->rcv_told >= BUF / 2)', 'c->rcv_read + BUF - c->rcv_told >= (c->peer == NET_IP ? BUF / 2 : 1))')):
    assert s.count(old) == 1
    s = s.replace(old, new)
open(p, 'w').write(s)
PY
echo 'every byte announced:'; bash build/try.sh
git checkout -q kernel/ user/
