# timeout: 200
# ---
make
echo '[test] PASS: e1000' > build/x.expect
scripts/qemu-check.sh -t 90 -k tests/pmm-high.keys -p build/net.pcap build/x.expect
tr -d '\r' < build/serial.log | sed -n '/^e1000:/,/PASS: e1000/p'
python3 scripts/pcap-check.py build/net.pcap
python3 - <<'PY'
import sys
sys.path.insert(0, 'scripts')
from importlib import import_module
ask, reply = import_module('pcap-check').packets('build/net.pcap')[:2]
print('ask  ', len(ask), ask.hex(' ', 2))
print('reply', len(reply), reply.hex(' ', 2))
PY
