# setup: make
# timeout: 120
# ---
sed -i 's|"c"(TSS_SEL + 8 \* cpu)|"c"(TSS_SEL)|' kernel/gdt.c                   # 第二顆也 ltr 第一格
git diff --stat kernel/gdt.c
make > /dev/null 2>&1
scripts/qemu-check.sh -c 2 -n none -t 20 -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | grep -a "^\[PM\]\|^acpi\|^smp\|: smp" | head -6
git checkout kernel/
