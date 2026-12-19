# timeout: 120
# ---
make
scripts/qemu-check.sh -t 25 -k tests/boot.keys tests/boot.expect
sed -n '/^shell:/,$p' build/serial.log
