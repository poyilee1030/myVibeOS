# timeout: 150
# ---
make
scripts/qemu-check.sh -t 45 -k tests/boot.keys tests/boot.expect
grep -a -A9 '^ramdisk:' build/serial.log
sed -n '/^vibeOS> ls/,$p' build/serial.log
