# setup: make
# timeout: 90
# ---
python3 - <<'PY'
p = 'kernel/file.c'
s = open(p).read()
old = '    mutex_lock(&f->pos);\n    int r = do_read(f, ubuf, len);\n    mutex_unlock(&f->pos);\n'
assert old in s
s = s.replace(old, old.replace('f->pos', 'fat_lock'))   # 以前的寫法：整個 read 都拿著 fat_lock
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'waitfor PANIC\nsleep 1\nquit\n' > build/x.keys
scripts/qemu-check.sh -t 50 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | tail -3
git checkout kernel/
