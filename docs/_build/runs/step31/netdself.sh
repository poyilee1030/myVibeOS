# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/net.c'
s = open(p).read()
old = '        e1000_poll(net_input);'
assert old in s
s = s.replace(old, old + '''
        uint8_t mac[6];                                      // 實驗：netd 收到封包之後自己去問 DNS 的 MAC
        static int once;
        if (!once++) { int r = arp_resolve(NET_DNS, mac); vga_write(r ? "[lab] netd: nobody answered\\n" : "[lab] netd: got it\\n"); }''')
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: arp' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -p build/x.pcap -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | sed -n '/^net:/,/arp: asked/p'
python3 - <<'PY'
import sys
sys.path.insert(0, 'scripts')
from importlib import import_module
m = import_module('pcap-check')
pkts = [x for x in m.packets('build/x.pcap')[2 * m.ROUNDS:] if m.ip(x[1][28:32]) == '10.0.2.3' or m.ip(x[1][38:42]) == '10.0.2.3']
for t, p in pkts[:4]:
    print(f'{t - pkts[0][0]:6.3f} s ', 'ask for 10.0.2.3' if p[21] == 1 else 'the answer is on the wire')
PY
git checkout kernel/
