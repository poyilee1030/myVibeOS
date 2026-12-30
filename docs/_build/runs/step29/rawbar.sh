# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/kernel.c'
s = open(p).read()
old = '    uint32_t empty = pci_read(31, 0, PCI_ID);'
assert old in s
s = s.replace(old, '''    vga_write("[lab] raw BAR0 of the display   "); print_hex32(pci_read(2, 0, PCI_BAR0)); vga_putchar('\\n');
    vga_write("[lab] raw BAR0 of the network   "); print_hex32(pci_read(3, 0, PCI_BAR0)); vga_putchar('\\n');
    vga_write("[lab] raw BAR1 of the network   "); print_hex32(pci_read(3, 0, PCI_BAR0 + 4)); vga_putchar('\\n');
    vga_write("[lab] raw command/status        "); print_hex32(pci_read(3, 0, PCI_COMMAND)); vga_putchar('\\n');
''' + old)
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'waitfor vibeOS> \ninfo pci\nsleep 1\nquit\n' > build/x.keys
echo '[test] PASS: pci' > build/x.expect
scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | grep '^.lab'
git checkout kernel/
