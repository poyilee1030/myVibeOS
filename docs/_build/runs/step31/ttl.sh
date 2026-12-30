# timeout: 120
# ---
make EXTRA_CFLAGS=-DARP_TTL=100 > /dev/null 2>&1
echo '[test] PASS: arp' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -p build/x.pcap -l build/x.log build/x.expect | sed -n 1p
python3 scripts/pcap-check.py build/x.pcap | sed -n 1p
