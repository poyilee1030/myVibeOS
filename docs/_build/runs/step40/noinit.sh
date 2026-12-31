# setup: make
# timeout: 120
# ---
sed -i '0,/^    lapic_ipi(c->apic_id, IPI_INIT);/{//d}' kernel/smp.c            # 不送 INIT，直接 STARTUP
git diff --stat kernel/smp.c
make > /dev/null 2>&1
scripts/qemu-check.sh -c 2 -n none -t 60 -k tests/until-init.keys -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | grep -a "^smp\|: smp"
git checkout kernel/
