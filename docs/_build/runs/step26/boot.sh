# timeout: 220
# ---
make
scripts/qemu-check.sh -t 90 -k tests/boot.keys tests/boot.expect
tr -d '\r' < build/serial.log > build/s.log
sed -n '/^\[test\] cow: forking/,/^\[test\] PASS: fork/p' build/s.log
