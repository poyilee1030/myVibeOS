# timeout: 120
# ---
make
scripts/qemu-check.sh -t 12 -k tests/boot.keys tests/boot.expect
cat build/serial.log
