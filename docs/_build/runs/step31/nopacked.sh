# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/arp.c'
s = open(p).read()
old = '''    uint32_t target_ip;
} __attribute__((packed));'''
assert old in s
open(p, 'w').write(s.replace(old, '''    uint32_t target_ip;
};'''))                                                      # 實驗：不加 packed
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
t, p = m.packets('build/x.pcap')[2 * m.ROUNDS]
print(len(p), 'bytes, from offset 28:', p[28:].hex(' '))
PY
git checkout kernel/
