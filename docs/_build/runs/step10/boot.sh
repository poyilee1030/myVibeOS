# timeout: 120
# ---
make
scripts/qemu-check.sh -t 8 -k tests/boot.keys tests/boot.expect
sed -n '/^paging/,$p' build/serial.log
