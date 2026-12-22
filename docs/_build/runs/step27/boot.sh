# timeout: 260
# ---
make
scripts/qemu-check.sh -t 125 -k tests/boot.keys tests/boot.expect
tr -d '\r' < build/serial.log > build/s.log
sed -n '/^pipe: pipe()/,/^\[test\] PASS: pipe/p' build/s.log
sed -n '/^vibeOS> cat notes.txt | wc/,/^vibeOS> exit/p' build/s.log | grep -v -E '\.ELF'
