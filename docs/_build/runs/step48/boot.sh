# setup: make
# timeout: 300
# ---
echo '[test] PASS: socket' > build/x.expect
python3 scripts/web-check.py --show / --show /status --show /nope.htm scripts/qemu-check.sh -t 100 -f 18080:80 -p build/web.pcap -k tests/httpd-loss.keys -l build/x.log build/x.expect | sed '/行期望/,$d'
tr -d '\r' < build/x.log | sed -n '/^vibeOS> httpd/,/^vibeOS> mem/p' | sed '$d'
python3 scripts/tcp-trace.py build/web.pcap 80 1
