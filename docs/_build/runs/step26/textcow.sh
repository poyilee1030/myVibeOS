# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/paging.c'
s = open(p).read()
old = '            if (st[j] & PG_WRITE) {'
assert old in s
open(p, 'w').write(s.replace(old, '            if (1) {               /* 實驗：唯讀的頁也標成 COW */'))
PY
make > /dev/null 2>&1
echo '[test] PASS: fork' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | grep -a -E '^\[test\] cow|killed (\(|the child)|wrote to its text|FAIL: fork' | head -n 8
git checkout kernel/paging.c
