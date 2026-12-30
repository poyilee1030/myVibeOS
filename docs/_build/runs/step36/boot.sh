# timeout: 200
# ---
make
scripts/qemu-check.sh -m 8 -n none -t 120 -k tests/swap.keys tests/swap.expect
tr -d '\r' < build/serial.log | sed -n '/^pmm: .* free frames/p; /^swap: 512/,/^.test. PASS: swap/{/swap/p}' | head -17
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> mem/,/^swap:/p'
