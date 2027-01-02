# setup: make
# timeout: 200
# ---
python3 - <<'PY'
p = 'kernel/file.c'
s = open(p).read()
for old, new in (('    struct file *f = grab(t, fd);\n    if (!f) {\n        return -EBADF;\n    }\n    int r = read_from', '    struct file *f = lookup(t, fd);\n    if (!f) {\n        return -EBADF;\n    }\n    int r = read_from'),
                 ('    int r = read_from(f, ubuf, len);\n    file_put(f);', '    int r = read_from(f, ubuf, len);')):
    assert s.count(old) == 1
    s = s.replace(old, new)
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter run threads' 'waitfor slept in read' 'sleep 5' quit > build/x.keys
echo '[test] PASS: swap' > build/x.expect
scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | tail -n 6
git checkout -q kernel/
