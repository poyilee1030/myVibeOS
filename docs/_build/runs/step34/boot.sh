# timeout: 200
# ---
make
scripts/qemu-check.sh -t 145 -k tests/boot.keys tests/boot.expect
tr -d '\r' < build/serial.log | sed -n '/^ata: primary/p;/^disk:/p'
tr -d '\r' < build/serial.log | sed -n '/^.test. user pages ran/,/^.test. all the/p'
tr -d '\r' < build/serial.log | sed -n '/^vm:/,/^.test. PASS: vm/p'
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> mem/,/^mem:/p'
