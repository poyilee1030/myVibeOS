# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/file.c'
s = open(p).read()
old = '            f->off = f->f.size;'
assert s.count(old) == 1
s = s.replace(old, '            ;')                                       # write 的時候不看檔尾了
s = s.replace('    f->off = 0;\n    f->refs = 1;\n    f->pos', '    f->off = flags & O_APPEND ? ff.size : 0;\n    f->refs = 1;\n    f->pos')   # 開檔時就設好
open(p, 'w').write(s)
PY
git diff --stat kernel/file.c
make > /dev/null 2>&1
printf 'waitfor vibeOS> \nsendkey a\nsendkey p\nsendkey p\nsendkey e\nsendkey n\nsendkey d\nsendkey ret\nwaitfor append: something\nquit\n' > build/x.keys
scripts/qemu-check.sh -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | grep '^append: two'
git checkout kernel/
