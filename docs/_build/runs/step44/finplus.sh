# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = '        c->rcv_nxt++;                  /* FIN 也佔一個序號 */'
assert s.count(old) == 1
s = s.replace(old, '        if (c->peer == NET_IP) c->rcv_nxt++;   /* 實驗：別人的 FIN 不算一個序號 */')
open(p, 'w').write(s)
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('tcp out') + 'waitfor they close first\nsleep 12\nquit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/tcp-stub.py scripts/qemu-check.sh -t 90 -p build/x.pcap -k build/x.keys -l build/x.log build/x.expect > /dev/null
python3 scripts/tcp-trace.py build/x.pcap 10081 1
git checkout -q kernel/
