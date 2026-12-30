# timeout: 200
# ---
make
scripts/qemu-check.sh -t 145 -k tests/boot.keys tests/boot.expect
tr -d '\r' < build/serial.log | sed -n '/^.test. COUNTER.ELF after loading/p'
tr -d '\r' < build/serial.log | sed -n '/^mmap:/,/^.test. PASS: mmap/p'
