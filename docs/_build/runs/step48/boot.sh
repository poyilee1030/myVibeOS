# setup: make
# timeout: 300
# ---
python3 scripts/web-check.py --show / --show /status --show /nope.htm scripts/qemu-check.sh -t 100 -f 18080:80 -p build/web.pcap -k tests/httpd-loss.keys tests/httpd-loss.expect
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> httpd/,/^vibeOS> mem/p'
python3 scripts/tcp-trace.py build/web.pcap 80 1
