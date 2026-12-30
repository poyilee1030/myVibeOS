# timeout: 200
# ---
make
scripts/qemu-check.sh -t 120 -n none -k tests/dirs.keys tests/dirs.expect
tr -d '\r' < build/serial.log | grep -a "sector reads"
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> pwd/,/^dirs: all/p'
python3 scripts/fsck.py build/disk.img
