# setup: make
# timeout: 300
# ---
python3 - <<'PY'
p = 'user/httpd.c'
s = open(p).read()
old = '        close(fd);  '
assert s.count(old) == 1
s = s.replace(old, '        /* 實驗：忘了關 */  ')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/web-check.py --show /how.txt --show /how.txt --show /how.txt --show /how.txt --show /how.txt --show /how.txt scripts/qemu-check.sh -t 100 -f 18080:80 -p build/x.pcap -k tests/httpd-loss.keys -l build/x.log build/x.expect | grep '^HTTP\|^curl'
git checkout -q kernel/ user/
