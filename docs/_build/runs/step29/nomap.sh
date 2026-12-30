# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/kernel.c'
s = open(p).read()
old = '    uint32_t empty = pci_read(31, 0, PCI_ID);'
assert old in s
s = s.replace(old, '''    print_hex32(*(volatile uint32_t *)pci_read(3, 0, PCI_BAR0));   // 實驗：BAR0 直接當指標
''' + old)
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'waitfor vibeOS> \ninfo pci\nsleep 1\nquit\n' > build/x.keys
echo '[test] PASS: pci' > build/x.expect
scripts/qemu-check.sh -t 40 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^#PF at 0xf/,$p' | head -n 3
git checkout kernel/
