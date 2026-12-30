# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/ip.c'
s = open(p).read()
old = '    h->sum     = 0;                    /* 算之前要先清掉 */\n'
assert old in s
open(p, 'w').write(s.replace(old, ''))                       # 實驗：算檢查和之前沒有清 0
PY
make > /dev/null 2>&1
echo '[test] PASS: socket' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -p build/x.pcap -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | sed -n '/^sock: 10.0.2.2/,/^sock: two proc/p'
python3 scripts/pcap-check.py build/x.pcap | sed -n 1,2p
git checkout kernel/
