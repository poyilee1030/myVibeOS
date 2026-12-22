# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/paging.c'
s = open(p).read()
old = '            cow_break(v);  '
assert old in s
open(p, 'w').write(s.replace(old, '            /* 實驗：kernel 替使用者寫之前不分開 */'))
PY
make > /dev/null 2>&1
echo '[test] PASS: fork' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | grep -a -E '^\[test\] cow|^fork: (child|parent)|FAIL' | head -n 10
git checkout kernel/paging.c
