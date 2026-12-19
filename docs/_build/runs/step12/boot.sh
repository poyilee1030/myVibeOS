# timeout: 120
# ---
make
scripts/qemu-check.sh -t 20 -k tests/boot.keys tests/boot.expect
sed -n '/^shell:/,$p' build/serial.log
