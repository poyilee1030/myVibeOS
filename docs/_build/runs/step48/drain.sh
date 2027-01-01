# setup: make
# timeout: 300
# ---
python3 - <<'PY'
p = 'user/httpd.c'
s = open(p).read()
old = 'for (int got = 0, n; got < 65536'
assert s.count(old) == 1
s = s.replace(old, 'for (int got = 0, n; 0 && got < 65536')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/web-check.py --only bad scripts/qemu-check.sh -t 110 -f 18080:80 -p build/x.pcap -k tests/httpd-loss.keys -l build/x.log build/x.expect | grep '主機'
git checkout -q kernel/ user/
