# timeout: 170
# ---
make
scripts/qemu-check.sh -t 90 -n none -k tests/files.keys tests/files.expect
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> echo a/,/^vibeOS> rm/p'
python3 scripts/fsck.py build/disk.img
