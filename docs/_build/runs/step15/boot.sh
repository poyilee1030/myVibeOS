# timeout: 150
# ---
make
scripts/qemu-check.sh -t 40 -k tests/boot.keys tests/boot.expect
grep -a -A9 '^syscall:' build/serial.log
sed -n '/^vibeOS> run hello/,$p' build/serial.log
