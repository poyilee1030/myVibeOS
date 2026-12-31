# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/wait.c'
s = open(p).read()
old = '    sched_lock();\n    if (intr && signal_pending(t)) {\n        sched_unlock();\n        if (l) spin_unlock(l);\n'
assert s.count(old) == 1
s = s.replace(old, '    if (l) spin_unlock(l);\n    sched_lock();\n    if (intr && signal_pending(t)) {\n        sched_unlock();\n')
old = '    t->state = TASK_BLOCKED;\n    if (l) spin_unlock(l);\n'
assert s.count(old) == 1
s = s.replace(old, '    t->state = TASK_BLOCKED;\n')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
scripts/qemu-check.sh -c 2 -n none -t 40 -k tests/until-init.keys -l build/x.log tests/smp-hotplug.expect | head -1
tr -d "\r" < build/x.log | tail -1
git checkout -q kernel/
