# setup: make
# timeout: 120
# ---
sed -i 's|^    call    \*%eax |    call    ap_main |' kernel/ap_boot.S          # 相對的 call：搬了家就跳錯地方
git diff --stat kernel/ap_boot.S
make > /dev/null 2>&1
scripts/qemu-check.sh -c 2 -n none -t 20 -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | grep -a "^\[PM\]\|^acpi\|^smp\|: smp" | head -6
git checkout kernel/
