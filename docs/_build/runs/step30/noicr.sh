# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/e1000.c'
s = open(p).read()
old = 'uint32_t why = reg_read(ICR);'
assert old in s
s = s.replace(old, 'uint32_t why = INT_RXT0;')             # 實驗：不讀 ICR
old = '    stats.irqs++;\n'
s = s.replace(old, old + '''    if (stats.irqs % 100000 == 0) { vga_write("[lab] interrupts so far: "); print_dec(stats.irqs); vga_putchar('\\n'); }\n''')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: e1000' > build/x.expect
scripts/qemu-check.sh -t 25 -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | sed -n '/^.test. e1000: sent/,$p' | head -n 4
git checkout kernel/
