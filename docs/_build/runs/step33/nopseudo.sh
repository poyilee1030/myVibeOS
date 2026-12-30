# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/udp.c'
s = open(p).read()
old = 'return sum_add(sum_add(0, &pseudo, sizeof pseudo), udp, len);'
assert old in s
s = s.replace(old, '(void)pseudo; return sum_add(0, udp, len);')   # 實驗：漏了假的標頭
open(p, 'w').write(s)
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc', '.': 'dot', '>': 'shift-dot'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('echo 10.0.2.2 10053 > dns.txt') + 'waitfor vibeOS> \n' + keys('host plain.test') + 'waitfor vibeOS> \n' + 'quit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: arp' > build/x.expect
python3 scripts/dns-stub.py scripts/qemu-check.sh -t 90 -k build/x.keys -p build/x.pcap -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> host/,/^host/p;/^sock: UDP/p'
cat build/dns-stub.log | wc -l
python3 scripts/pcap-check.py build/x.pcap | grep UDP | sed -n 1p
git checkout kernel/ user/
