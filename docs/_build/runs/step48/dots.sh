# setup: make
# timeout: 300
# ---
python3 - <<'PY'
p = 'user/httpd.c'
s = open(p).read()
old = "if (n > from && path[from] == '.') return 0;"
assert s.count(old) == 1
s = s.replace(old, '/* 實驗：不看 .. */')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/web-check.py --show /../notes.txt scripts/qemu-check.sh -t 60 -f 18080:80 -p build/x.pcap -k tests/httpd-loss.keys -l build/x.log build/x.expect | sed -n '1,/03 after/p'
git checkout -q kernel/ user/
