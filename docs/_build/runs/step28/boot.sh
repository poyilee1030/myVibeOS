# timeout: 200
# ---
make
scripts/qemu-check.sh -t 60 -k tests/signal.keys tests/signal.expect
tr -d '\r' < build/serial.log > build/s.log
sed -n '/^signal: a loop/,/^\[test\] PASS: signal/p' build/s.log
sed -n '/^vibeOS> loop$/,$p' build/s.log
