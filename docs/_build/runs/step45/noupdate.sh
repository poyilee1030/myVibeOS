# setup: make
# timeout: 200
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = 'c->rcv_read + BUF - c->rcv_told >= BUF / 2)'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, 'c->peer == NET_IP && ' + old + '   /* 實驗：對方是別台機器的時候不說 */'))
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('tcp data') + 'waitfor they read slowly\nsleep 15\nquit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/tcp-stub.py scripts/qemu-check.sh -t 75 -p build/x.pcap -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> tcp data/,$p'
python3 scripts/tcp-trace.py build/x.pcap 10087 | sed -n '1p;12,18p'
git checkout -q kernel/ user/
