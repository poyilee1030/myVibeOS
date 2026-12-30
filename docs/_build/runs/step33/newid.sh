# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'user/dns.c'
s = open(p).read()
old = '        int w = write(fd, (char *)ask, asked);'
assert old in s
s = s.replace(old, '        ask[1]++;                                        /* 實驗：每次重送都換識別碼 */\n' + old)
open(p, 'w').write(s)
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc', '.': 'dot', '>': 'shift-dot'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('echo 10.0.2.2 10053 > dns.txt') + 'waitfor vibeOS> \n' + keys('host late.test') + 'waitfor vibeOS> \n' + 'quit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: arp' > build/x.expect
python3 scripts/dns-stub.py scripts/qemu-check.sh -t 90 -k build/x.keys -p build/x.pcap -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^host/p;/^late/p'
cat build/dns-stub.log
git checkout kernel/ user/
