# setup: make
# timeout: 250
# ---
python3 - <<'PY'
import re
p = 'kernel/tcp.c'
s = open(p).read()
s, n = re.subn(r'(#define RESENDS(_SYN)? +)\d', r'\g<1>0', s)      # 實驗：一次都不重送
assert n == 2
open(p, 'w').write(s)
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('tcp loss') + 'waitfor first data\nwaitfor first data\nwaitfor third\nquit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/tcp-stub.py python3 scripts/bad-wire.py scripts/qemu-check.sh -n wire -t 90 -p build/x.pcap -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> tcp loss/,/third/p'
git checkout -q kernel/ user/
