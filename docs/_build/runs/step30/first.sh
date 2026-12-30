# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/kernel.c'
s = open(p).read()
old = '    vga_write("[test] e1000: received ");'
assert old in s
s = s.replace(old, '''    vga_write("[lab] the first reply took "); print_dec((pit_ticks() - lab0) * 10); vga_write(" ms\\n");
''' + old)
old = '    int ok = e1000_send(arp_ask, sizeof arp_ask) == 0;'
assert old in s
s = s.replace(old, '    uint32_t lab0 = pit_ticks();\n' + old)
old = '    e1000_get_stats(&s1);'
s = s.replace(old, '''    vga_write("[lab] the next 100 took "); print_dec((pit_ticks() - lab1) * 10); vga_write(" ms\\n");
''' + old)
s = s.replace('    uint32_t done = 0;\n    while (done < NIC', '    uint32_t done = 0, lab1 = pit_ticks();\n    while (done < NIC')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: e1000' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | grep '^.lab'
git checkout kernel/
