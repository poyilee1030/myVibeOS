# setup: make
# timeout: 120
# ---
sed -i 's|^    lapic_eoi();$|    __asm__ volatile ("outb %%al, $0x20" : : "a"((uint8_t)0x20));|' kernel/smp.c      # EOI 送給 8259
git diff --stat kernel/
make 2>&1 | grep -i "error"
scripts/qemu-check.sh -c 2 -n none -t 20 -l build/x.log tests/smp-hotplug.expect > /dev/null
tr -d '\r' < build/x.log | tail -3
git checkout kernel/
