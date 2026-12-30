# timeout: 200
# ---
make
python3 scripts/dns-stub.py scripts/qemu-check.sh -t 150 -k tests/dns.keys -p build/dns.pcap tests/dns.expect
tr -d '\r' < build/serial.log | sed -n '/^.test. udp/p;/^sock: UDP/p'
tr -d '\r' < build/serial.log | sed -n '/^vibeOS> echo/,$p'
python3 scripts/pcap-check.py build/dns.pcap dns
python3 - <<'PY'
import sys
sys.path.insert(0, 'scripts')
from importlib import import_module
m = import_module('pcap-check')
udp = [(t, mine, d) for t, mine, who, proto, d in m.ip_packets(m.packets('build/dns.pcap'))[1] if proto == 17]
for t, mine, d in [x for x in udp if b'\x05alias' in x[2]]:   # 問 alias.test 的一問一答：8 bytes 的 UDP 標頭另外印
    print('ask:   ' if mine else 'answer:', f'port {int.from_bytes(d[:2], "big")} -> {int.from_bytes(d[2:4], "big")}, length {int.from_bytes(d[4:6], "big")}, checksum {d[6:8].hex()}')
    for i in range(8, len(d), 16):
        print(f'  {i - 8:3d}  {d[i:i + 16].hex(" "):47s}  {"".join(chr(c) if 32 <= c < 127 else "." for c in d[i:i + 16])}')
late = [x for x in udp if b'\x04late' in x[2]]
for t, mine, d in late:
    print(f'{t - late[0][0]:5.2f} s ', 'ask   ' if mine else 'answer', 'id', d[8:10].hex())
PY
