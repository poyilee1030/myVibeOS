# timeout: 120
# ---
make
scripts/qemu-check.sh -c 2 -t 90 -k tests/smp.keys -l build/smp.log tests/smp.expect
tr -d '\r' < build/smp.log | grep -a "^acpi\|^cpu\|^smp"
python3 scripts/smp-check.py build/smp.log 2
grep -a "^CPU#\|HLT\|^TR\|^CR0" build/smp.monitor.log | cut -c1-78
