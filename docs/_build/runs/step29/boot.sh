# timeout: 200
# ---
make
cat > build/pci.keys <<'KEYS'
waitfor vibeOS> 
info pci
sleep 1
quit
KEYS
echo '[test] PASS: pci' > build/pci.expect
scripts/qemu-check.sh -t 90 -k build/pci.keys build/pci.expect
tr -d '\r' < build/serial.log | sed -n '/^pci: devices/,/PASS: pci/p'
tr -d '\r' < build/serial.monitor.log | sed -n '/device   3, function 0/,/BAR1/p'
python3 scripts/pci-check.py build/serial.log
scripts/qemu-check.sh -t 90 -n none -k tests/no-nic.keys -l build/no-nic.log tests/no-nic.expect
tr -d '\r' < build/no-nic.log | grep '^pci: no'
