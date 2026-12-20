# timeout: 150
# ---
make
scripts/qemu-check.sh -t 45 -k tests/boot.keys tests/boot.expect
grep -a -B1 -A15 '^files: open("notes.txt")' build/serial.log
grep -a -A1 '^vibeOS> mem' build/serial.log
