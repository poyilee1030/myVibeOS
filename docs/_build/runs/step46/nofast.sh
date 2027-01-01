# setup: make
# timeout: 250
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = 'if (++c->dups == 3 &&'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, 'if (0 &&'))   # 實驗：只靠逾時
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('tcp loss') + 'waitfor third\nsleep 1\nquit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/tcp-stub.py python3 scripts/bad-wire.py scripts/qemu-check.sh -n wire -t 60 -p build/x.pcap -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep third
python3 scripts/tcp-trace.py build/x.pcap 10097 | sed -n '5,26p'
git checkout -q kernel/ user/
