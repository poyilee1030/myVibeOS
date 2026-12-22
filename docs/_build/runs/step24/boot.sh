# timeout: 220
# ---
make
scripts/qemu-check.sh -t 90 -k tests/boot.keys tests/boot.expect
tr -d '\r' < build/serial.log > build/s.log
sed -n '/^args: argc = 4/,/^\[test\] PASS: argv/p' build/s.log
sed -n '/^\[test\] user frame/,/^\[test\] HEAP.ELF (pid 22)/p' build/s.log
sed -n '/^vibeOS> wc notes/,/^notes.txt: cannot run/p' build/s.log
