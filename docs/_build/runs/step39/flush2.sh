# setup: make
# timeout: 500
# ---
python3 - <<'PY'
p = 'kernel/journal.c'
s = open(p).read()
old = '''    if (disk_flush() != 0) return -1;
    clear_mark();'''
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, '''    clear_mark();             /* ② 之後不 flush */'''))
PY
git diff --stat kernel/journal.c
make > /dev/null 2>&1
python3 scripts/crash-test.py | sed -n '1,6p;$p'
git checkout kernel/
