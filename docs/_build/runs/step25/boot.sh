# timeout: 220
# ---
make
scripts/qemu-check.sh -t 90 -k tests/boot.keys tests/boot.expect
tr -d '\r' < build/serial.log > build/s.log
sed -n '/^\[test\] sleep(500)/,/^\[test\] PASS: races/p' build/s.log
sed -n '/^vibeOS> sleep 5/,/^aaaa/p' build/s.log
