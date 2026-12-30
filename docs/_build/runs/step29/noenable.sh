# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/pci.c'
s = open(p).read()
assert 'return 0x80000000u | dev' in s
s = s.replace('return 0x80000000u | dev', 'return dev')      # 實驗：忘了 bit 31
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'waitfor vibeOS> \ninfo pci\nsleep 1\nquit\n' > build/x.keys
echo '[test] PASS: pci' > build/x.expect
scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^pci: devices/,/PASS: pci/p'
git checkout kernel/
