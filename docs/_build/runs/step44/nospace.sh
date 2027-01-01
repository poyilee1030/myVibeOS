# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = '        if (c->state == TIME_WAIT && !c->held && (!best'
assert s.count(old) == 1
s = s.replace(old, '        if (0 && (!best                /* 實驗：TIME_WAIT 一定要等滿 60 秒 */')
open(p, 'w').write(s)
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('tcp out') + 'waitfor we close first: \nwaitfor vibeOS> \nquit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/tcp-stub.py scripts/qemu-check.sh -t 90 -f 10088:80 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep '100 times, we'
git checkout -q kernel/
