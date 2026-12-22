# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/wait.c'
s = open(p).read()
old = "    while (s->count == 0) {\n"
assert old in s
s = s.replace(old, old + "        irq_restore(flags); task_yield(); flags = irq_save();   /* 實驗：檢查完、還沒睡，中間被換走 */\n")
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: races' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | grep -a -E -A3 '^\[test\] 2 tasks' | head -n 12
git checkout kernel/wait.c
