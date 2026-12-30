# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/ip.c'
s = open(p).read()
old = '? dst : NET_GATEWAY;'
assert old in s
open(p, 'w').write(s.replace(old, '? dst : dst;'))           # 實驗：不管在哪裡，都直接找它
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -p build/x.pcap -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | grep '192.0.2.1'
python3 - <<'PY'
import sys
sys.path.insert(0, 'scripts')
from importlib import import_module
m = import_module('pcap-check')
pkts = [(t, p) for t, p in m.packets('build/x.pcap') if p[12:14] == b'\x08\x06' and m.ip(p[38:42]) == '192.0.2.1']
for t, p in pkts:
    print(f'{t - pkts[0][0]:5.2f} s  who is {m.ip(p[38:42])}? tell {m.ip(p[28:32])}')
PY
git checkout kernel/
