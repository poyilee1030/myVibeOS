# timeout: 150
# ---
make
scripts/qemu-check.sh -t 45 -k tests/boot.keys tests/boot.expect
grep -a -A13 '^\[test\] PASS: syscall' build/serial.log
sed -n '/^vibeOS> run hello/,/^hello exited/p' build/serial.log
grep -a -A1 '^vibeOS> mem' build/serial.log
