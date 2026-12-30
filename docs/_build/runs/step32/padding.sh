# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/ip.c'
s = open(p).read()
old = 'icmp_input(src, p + hlen, total - hlen);'
assert old in s
open(p, 'w').write(s.replace(old, 'icmp_input(src, p + hlen, len - hlen);'))   # 實驗：用收到的長度，不看標頭寫的
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -p build/x.pcap -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | sed -n '/^.test. icmp/p;/^sock: 10.0.2.2/p;/^.test. SOCK/p'
python3 - <<'PY'
import sys
sys.path.insert(0, 'scripts')
from importlib import import_module
m = import_module('pcap-check')
p = [p for t, p in m.packets('build/x.pcap') if p[30:34] == bytes([10, 0, 2, 77]) and p[12:14] == b'\x08\x00'][0]
print('our answer to 10.0.2.77:', p[42:].hex(' '))
PY
git checkout kernel/
