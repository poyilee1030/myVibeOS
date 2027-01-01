# setup: make
# timeout: 300
# ---
python3 - <<'PY'
p = 'kernel/tcp.c'
s = open(p).read()
old = '    if (!c) {                          /* 滿了：不理他，他等一下會再送 */\n        kfree(r);\n'
assert s.count(old) == 1
s = s.replace(old, '    if (!c) {\n        kfree(r);\n        refuse(s);   /* 實驗：滿了就說沒有 */\n')
h = open('user/httpd.c').read()
open('user/httpd.c', 'w').write(h.replace('listen(door, 8)', 'listen(door, 1)'))
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/web-check.py --only together scripts/qemu-check.sh -t 60 -f 18080:80 -p build/x.pcap -k tests/httpd-loss.keys -l build/x.log build/x.expect | grep '主機'
git checkout -q kernel/ user/
