# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/task.c'
s = open(p).read()
for old, new in (("        sleep_on(&sleepers);\n", "        irq_restore(flags); task_yield(); flags = irq_save();   /* 實驗：空轉，一直讓出、一直看時間 */\n"),
                 ("        sleep_on(&t->exited); ", "        irq_restore(flags); task_yield(); continue; ")):
    assert old in s
    s = s.replace(old, new)
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: races' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | grep -a -E '^\[test\] (sleep|wait|FAIL: wait|PASS: wait)' | head -n 12
git checkout kernel/task.c
