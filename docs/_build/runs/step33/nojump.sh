# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'user/dns.c'
s = open(p).read()
old = ' || ++jumps > 16) return -1;'
assert old in s
s = s.replace(old, ') return -1;\n            (void)jumps;                                 /* 實驗：指標跳幾次都可以 */')
open(p, 'w').write(s)
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc', '.': 'dot', '>': 'shift-dot'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('echo 10.0.2.2 10053 > dns.txt') + 'waitfor vibeOS> \n' + keys('host loop.test') + 'sleep 3\n' + keys('echo hello') + 'sleep 1\nsendkey ctrl-c\nwaitfor vibeOS> \n' + keys('echo still here') + 'waitfor vibeOS> \n' + 'quit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: arp' > build/x.expect
python3 scripts/dns-stub.py scripts/qemu-check.sh -t 90 -k build/x.keys -p build/x.pcap -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> host/,$p'
git checkout kernel/ user/
