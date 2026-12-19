# timeout: 120
# ---
make
scripts/qemu-check.sh -t 8 -k tests/boot.keys tests/boot.expect
sed -n '/^heap:/,$p' build/serial.log
