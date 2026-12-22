# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/wait.c'
s = open(p).read()
old = "    while (m->owner) {"
assert old in s
s = s.replace(old, "    if (m->owner) {               /* 實驗：醒來不再看一次 */")
s = s.replace("    if (m->owner != task_current()) {", "    if (0) {")
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: races' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | grep -a -E '^\[test\] (2 tasks|FAIL: sync|PASS: sync)' | head -n 12
git checkout kernel/wait.c
