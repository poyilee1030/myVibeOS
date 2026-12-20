# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/ata.c'
s = open(p).read()
old = """            if (wait_drq() != 0) {                 /* ④ 每個磁區都要等：硬碟一個一個準備 */
                return -1;
            }
"""
assert old in s
s = s.replace(old, "            /* 實驗：不等 DRQ，送完命令就搬 */\n")
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: fat' > build/x.expect
scripts/qemu-check.sh -t 15 -l build/x.log build/x.expect | head -n 1
grep -a -E '^(ata|disk|fat):|\[test\] (ata|PASS: ata|FAIL|root|text)' build/x.log | tr -d '\r' | LC_ALL=C tr -c '\n -~' '?' | head -n 10
git checkout kernel/ata.c
