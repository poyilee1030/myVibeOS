# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/net.c'
s = open(p).read()
old = 'h->type = htons(type);'
assert old in s
open(p, 'w').write(s.replace(old, 'h->type = type;'))        # 實驗：忘了 htons
PY
make > /dev/null 2>&1
echo '[test] PASS: arp' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -p build/x.pcap -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | sed -n '/^net:/,/arp: asked/p'
python3 scripts/pcap-check.py build/x.pcap | head -n 2
git checkout kernel/
