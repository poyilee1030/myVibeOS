# timeout: 150
# ---
make
scripts/qemu-check.sh -t 40 -k tests/boot.keys tests/boot.expect
grep -a -A5 '^tasks:' build/serial.log
sed -n '/^vibeOS> ps/,$p' build/serial.log
