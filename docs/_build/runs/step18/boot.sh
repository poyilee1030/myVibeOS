# timeout: 150
# ---
make
scripts/qemu-check.sh -t 45 -k tests/boot.keys tests/boot.expect
grep -a 'CR0' build/serial.log
grep -a -A8 '^\[test\] PASS: elf' build/serial.log
sed -n '/^vibeOS> run hello/,/^hello exited/p' build/serial.log
