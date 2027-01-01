# timeout: 400
# ---
make
python3 scripts/tcp-stub.py python3 scripts/bad-wire.py scripts/qemu-check.sh -n wire -t 200 -p build/tcp-loss.pcap -k tests/tcp-loss.keys tests/tcp-loss.expect
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> tcp loss/,/^tcp: all/p'
trace() { python3 scripts/tcp-trace.py build/tcp-loss.pcap $1; }
trace 10099 | tail -n 9
trace 10097 | sed -n '5,26p'
trace 10098 > build/open.txt
grep -n -m1 -B1 -A11 '<-.*視窗 0$' build/open.txt
python3 scripts/pcap-check.py build/tcp-loss.pcap tcp-loss
