# timeout: 200
# ---
make
echo '[test] PASS: arp' > build/x.expect
scripts/qemu-check.sh -t 90 -k tests/pmm-high.keys -p build/net.pcap build/x.expect
tr -d '\r' < build/serial.log | sed -n '/^.test. net: sleep/,/PASS: arp/p'
python3 scripts/pcap-check.py build/net.pcap
python3 - <<'PY'
import sys
sys.path.insert(0, 'scripts')
from importlib import import_module
m = import_module('pcap-check')
pkts = m.packets('build/net.pcap')[2 * m.ROUNDS:]          # Step 30 的 101 組之後
t0 = pkts[0][0]
for t, p in pkts:
    op, sip, tip = p[21], m.ip(p[28:32]), m.ip(p[38:42])
    print(f'{t - t0:5.2f} s  {p[6:12].hex(":")} -> {p[:6].hex(":")}', f'who is {tip}? tell {sip}' if op == 1 else f'{sip} is {p[22:28].hex(":")}')
PY
