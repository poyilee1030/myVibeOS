# setup: make
# timeout: 200
# ---
python3 - <<'PY'
p = 'user/get.c'
s = open(p).read()
old = 'if (size >= 0 && got < size) {'
assert s.count(old) == 1
s = s.replace(old, 'if (0) {   /* 實驗：不核對 */')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'waitfor vibeOS> \nenter run get 10.0.2.2:8001/lie > x.txt\nwaitfor vibeOS> \nenter wc x.txt\nwaitfor vibeOS> \nquit\n' > build/x.keys
echo '[test] PASS: socket' > build/x.expect
python3 scripts/http-stub.py scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> /,$p' | sed '$d'
git checkout -q user/
