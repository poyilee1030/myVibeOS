# setup: make
# timeout: 200
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = 'c->snd_wnd > flying ? c->snd_wnd - flying : 0;'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, 'BUF;                     /* 實驗：不管對方放得下多少 */'))
def keys(line):
    return ''.join('sendkey ' + {' ': 'spc'}.get(c, c) + '\n' for c in line) + 'sendkey ret\n'
open('build/x.keys', 'w').write('waitfor vibeOS> \n' + keys('tcp data') + 'waitfor they read slowly\nquit\n')
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/tcp-stub.py scripts/qemu-check.sh -t 75 -p build/x.pcap -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> tcp data/,$p'
python3 scripts/tcp-trace.py build/x.pcap 10086 > build/x.txt
grep -n -m1 -A7 '<-.*視窗 0$' build/x.txt
git checkout -q kernel/ user/
