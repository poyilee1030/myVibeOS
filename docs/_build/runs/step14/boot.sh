# timeout: 150
# ---
make
scripts/qemu-check.sh -t 40 -k tests/boot.keys tests/boot.expect
grep -a -A11 '^gdt:' build/serial.log
