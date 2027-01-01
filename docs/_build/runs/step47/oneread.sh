# setup: make
# timeout: 200
# ---
python3 - <<'PY'
p = 'user/get.c'
s = open(p).read()
old = '''        int n = read(fd, buf, sizeof buf);
'''
assert s.count(old) == 1
s = s.replace(old, '''        static int once;
        int n = once++ ? 0 : read(fd, buf, sizeof buf);    /* 實驗：以為一次 read 就讀完了 */
''')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'waitfor vibeOS> \nenter get 10.0.2.2:8000/notes.txt | wc\nwaitfor vibeOS> \nenter get 10.0.2.2:8001/drip\nwaitfor vibeOS> \nquit\n' > build/x.keys
echo '[test] PASS: socket' > build/x.expect
python3 scripts/http-stub.py scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> /,$p' | sed '$d'
git checkout -q user/
