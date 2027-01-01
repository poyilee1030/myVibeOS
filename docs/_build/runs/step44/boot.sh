# timeout: 300
# ---
make
python3 scripts/tcp-stub.py scripts/qemu-check.sh -t 200 -f 10088:80 -p build/tcp.pcap -k tests/tcp.keys tests/tcp.expect
tr -d '\r' < build/serial.log | sed -n '/^.test. tcp/,/PASS: tcp/p'
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> tcp out/,/LOCAL/p'
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> tcp dead/,/^no TCP/p'
for port in '10080 3' '10081 1' '10082 1' '10083 1' '80 1'; do python3 scripts/tcp-trace.py build/tcp.pcap $port; done
grep 10084 build/tcp-stub.log
python3 scripts/pcap-check.py build/tcp.pcap tcp
