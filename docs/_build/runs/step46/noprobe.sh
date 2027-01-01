# setup: make
# timeout: 250
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = 'room ? room : (uint32_t)probe;'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, 'room;'))   # 實驗：視窗是 0 就只是等
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('tcp loss') + 'waitfor third\nsleep 40\nquit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/tcp-stub.py python3 scripts/bad-wire.py scripts/qemu-check.sh -n wire -t 100 -p build/x.pcap -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/third/,$p'
python3 scripts/tcp-trace.py build/x.pcap 10098 | tail -n 2
git checkout -q kernel/ user/
