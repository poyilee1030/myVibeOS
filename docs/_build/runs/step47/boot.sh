# timeout: 300
# ---
make
python3 scripts/dns-stub.py python3 scripts/http-stub.py scripts/qemu-check.sh -t 120 -p build/get.pcap -k tests/get.keys tests/get.expect
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> run get http/,/^vibeOS> mem/p'
python3 scripts/tcp-trace.py -d build/get.pcap 8000 2 > build/talk.txt
sed -n '1,26p' build/talk.txt
python3 scripts/http-check.py build/disk.img
