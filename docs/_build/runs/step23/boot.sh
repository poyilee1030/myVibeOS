# timeout: 220
# ---
make
scripts/qemu-check.sh -t 100 -k tests/boot.keys tests/boot.expect
tr -d '\r' < build/serial.log > build/s.log
sed -n '/^\[test\] fat write: BIG/,/^\[test\] PASS: fat write/p' build/s.log
sed -n '/^wfile: creat/,/^\[test\] PASS: wfile/p' build/s.log
sed -n '/^vibeOS> echo hello disk/,/^13 files/p' build/s.log
scripts/qemu-check.sh -r -t 40 -k tests/reboot.keys -l build/serial-reboot.log tests/reboot.expect
tr -d '\r' < build/serial-reboot.log | sed -n '/^vibeOS> cat keep.txt/,/^still here/p'
