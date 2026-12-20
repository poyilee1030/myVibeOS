# setup: make
# timeout: 90
# ---
python3 - kernel/kernel.c <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
at = "    ok &= (cc != 0 && cd != 0);\n"
assert at in s
s = s.replace(at, at + '    vga_write("[exp] in 30 ticks: C ran "); print_dec(c->runs); vga_write(" times, D ran ");'
              ' print_dec(d->runs); vga_write(" times, kernel ran "); print_dec(task_current()->runs);'
              ' vga_write(" times since boot\\n");\n')
open(p, "w").write(s)
PY
make > /dev/null 2>&1
echo 'PASS: tasks' > build/x.expect
scripts/qemu-check.sh -t 6 -l build/x.log build/x.expect | head -n 1
grep -a -e '^\[test\] preempt' -e '^\[exp\]' build/x.log
git checkout kernel/kernel.c
