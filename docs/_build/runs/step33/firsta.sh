# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'user/dns.c'
s = open(p).read()
old = '            if (same_name(owner, want)) {\n                if (type == TYPE_A && len == 4) {'
assert old in s
s = s.replace(old, '            {                                                /* 實驗：第一筆就當成位址 */\n                {')
open(p, 'w').write(s)
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc', '.': 'dot', '>': 'shift-dot'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('echo 10.0.2.2 10053 > dns.txt') + 'waitfor vibeOS> \n' + keys('host plain.test') + 'waitfor vibeOS> \n' + keys('host alias.test') + 'waitfor vibeOS> \n' + 'quit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: arp' > build/x.expect
python3 scripts/dns-stub.py scripts/qemu-check.sh -t 90 -k build/x.keys -p build/x.pcap -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^plain/p;/^alias/p'
git checkout kernel/ user/
