# timeout: 150
# ---
make
scripts/qemu-check.sh -t 70 -k tests/boot.keys tests/boot.expect
tr -d '\r' < build/serial.log > build/s.log
sed -n '/^\[test\] readdir/p' build/s.log
sed -n '/^init: started SHELL.ELF (pid 16)/,/^shell: type/p' build/s.log
sed -n '/^vibeOS> mem/,/^mem:/p' build/s.log
sed -n '/^vibeOS> ps/,/SHELL.ELF$/p' build/s.log
sed -n '/^vibeOS> exit/,/^again/p' build/s.log
