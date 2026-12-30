# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/e1000.c'
s = open(p).read()
old = 'cmd | PCI_CMD_MASTER);'
assert old in s
open(p, 'w').write(s.replace(old, 'cmd);'))               # 實驗：不開 bus master
PY
make > /dev/null 2>&1
echo '[test] PASS: e1000' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -p build/x.pcap -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^e1000:/,/e1000$/p'
python3 scripts/pcap-check.py build/x.pcap
git checkout kernel/
