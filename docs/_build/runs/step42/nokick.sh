# setup: make
# timeout: 120
# ---
cat > build/lat.py <<'PY'
p = 'kernel/kernel.c'
s = open(p).read()
old = '        uint32_t before = all_kicks();\n'
assert s.count(old) == 1
s = s.replace(old, old + '        uint32_t t0 = lat_now();\n')
old = '        kicks[i & 1] += all_kicks() - before;\n'
s = s.replace(old, old + '        lat += (lat_now() - t0) / 1000;\n')
old = '    irq_restore(irq);\n    for (int i = 0; !made'
assert s.count(old) == 1
s = s.replace(old, '    vga_write("20 times: "); print_dec(lat); vga_write(" thousand cycles\\n");\n' + old)
s = s.replace('static int gets_kicked(void) {', 'static uint32_t lat_now(void) { uint32_t lo, hi; __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi)); return lo; }\nstatic uint32_t lat;\nstatic int gets_kicked(void) {')
open(p, 'w').write(s)
PY
for how in kick nokick; do
  python3 build/lat.py
  [ "$how" = nokick ] && sed -i 's/^                smp_kick(n);$/                ;/' kernel/task.c      # 只記下來，不送中斷
  make 2>&1 | grep -i "error"
  scripts/qemu-check.sh -c 2 -n none -t 20 -k tests/until-init.keys -l build/x.log tests/smp-hotplug.expect > /dev/null
  echo "$how: $(tr -d '\r' < build/x.log | grep -a '^20 times')"
  tr -d '\r' < build/x.log | grep -a "sleeping CPU"
  git checkout -q kernel/
done
