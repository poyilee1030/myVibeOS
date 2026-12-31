# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/isr_stubs.S'
s = open(p).read()
s = s.replace('cpu_idle:\n    call    klock_release\n', 'cpu_idle:\n').replace('    cli\n    call    klock_acquire\n', '    cli\n')
open(p, 'w').write(s.replace('.global cpu_idle, cpu_idle_wake', '.global cpu_idle, cpu_idle_wake\ncpu_idle_wake = 0').replace('\ncpu_idle_wake:\n', '\n'))
PY
git diff --stat kernel/isr_stubs.S
make 2>&1 | grep -i error
scripts/qemu-check.sh -c 2 -n none -t 30 -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | tail -2
git checkout kernel/
