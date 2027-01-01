# setup: make
# timeout: 200
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = '        net_wake();                    /*'
assert s.count(old) == 1
s = s.replace(old, '        /* 實驗：不叫醒 netd */        /*')
open(p, 'w').write(s)
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \nset_link net0 off\n' + keys('tcp dead') + 'sleep 55\n' + keys('echo hello') + 'sendkey ctrl-c\nwaitfor vibeOS> \n' + keys('netstat') + 'waitfor vibeOS> \nquit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
scripts/qemu-check.sh -t 120 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> tcp dead/,$p'
git checkout -q kernel/
