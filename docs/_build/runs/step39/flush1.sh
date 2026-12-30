# setup: make
# timeout: 500
# ---
python3 - <<'PY'
p = 'kernel/journal.c'
s = open(p).read()
old = '''&batch) != 0 || disk_flush() != 0) {'''
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, '''&batch) != 0) {     /* ① 之後不 flush */'''))
PY
git diff --stat kernel/journal.c
make > /dev/null 2>&1
python3 scripts/crash-test.py | sed -n '1,6p;$p'
git checkout kernel/
