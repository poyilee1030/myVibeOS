# setup: make
# timeout: 300
# ---
python3 - <<'PY'
p = 'user/httpd.c'
s = open(p).read()
old = 'while (!hand_over(door, fd)) sleep(50);'
assert s.count(old) == 1
s = s.replace(old, 'talk(fd);   /* 實驗：自己服務，不 fork */')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
python3 scripts/web-check.py --only silent scripts/qemu-check.sh -t 90 -f 18080:80 -p build/x.pcap -k tests/httpd-loss.keys -l build/x.log build/x.expect | grep '主機' | sed "s/, b'.*/ …/; s/, b.'.*/ …/"
git checkout -q kernel/ user/
