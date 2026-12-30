# timeout: 200
# ---
make
scripts/qemu-check.sh -t 90 -k tests/ping.keys -p build/net.pcap tests/ping.expect
tr -d '\r' < build/serial.log | sed -n '/^.test. ip: checksum/,/PASS: socket/p'
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> ping/,$p'
python3 scripts/pcap-check.py build/net.pcap ping
python3 - <<'PY'
import sys
sys.path.insert(0, 'scripts')
from importlib import import_module
m = import_module('pcap-check')
pkts = [(t, p) for t, p in m.packets('build/net.pcap') if p[12:14] == b'\x08\x00' and len(p) == 98]   # shell 裡的 ping：56 bytes 的內容
print(pkts[0][1].hex(' '))
t0 = pkts[8][0]                                              # 第三個指令：兩個 ping 同時跑
for t, p in pkts[8:12] + pkts[12:14]:
    print(f'{t - t0:5.2f} s  {m.ip(p[26:30])} -> {m.ip(p[30:34])}', 'ask   ' if p[34] == 8 else 'answer', f'id {p[38:40].hex()} seq {p[41]}')
PY
