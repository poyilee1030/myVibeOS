# timeout: 150
# ---
make
scripts/qemu-check.sh -t 70 -k tests/boot.keys tests/boot.expect
tr -d '\r' < build/serial.log > build/s.log
sed -n '/^ata:/,/^fat:/p' build/s.log
python3 scripts/disk-check.py build/os.img
