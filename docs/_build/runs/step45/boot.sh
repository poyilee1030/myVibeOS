# timeout: 300
# ---
make
python3 scripts/tcp-stub.py scripts/qemu-check.sh -t 150 -p build/tcp-data.pcap -k tests/tcp-data.keys tests/tcp-data.expect
tr -d '\r' < build/serial.log | sed -n '/^tcp: to ourselves/,/^tcp: a child wrote/p'
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> tcp data/,/^tcp: all/p'
python3 scripts/tcp-trace.py build/tcp-data.pcap 10089 > build/check.txt
awk '/^10/ { n++ } n == 2' build/check.txt | head -14
python3 scripts/tcp-trace.py build/tcp-data.pcap 10087 > build/late.txt
sed -n '1,14p' build/late.txt
python3 scripts/tcp-trace.py build/tcp-data.pcap 10086 > build/slow.txt
grep -n -m1 -B3 -A3 '<-.*視窗 0$' build/slow.txt
python3 scripts/pcap-check.py build/tcp-data.pcap tcp-data
