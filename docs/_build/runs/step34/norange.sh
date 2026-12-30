# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/paging.c'
s = open(p).read()
old = '            vm_fault(v, write);  '
assert old in s
open(p, 'w').write(s.replace(old, '            (void)0; /* 實驗：只看現在有沒有頁框 */'))
PY
make > /dev/null 2>&1
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -t 50 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | sed -n '/^vm: wrote/,/^vm: read() into/p'
git checkout kernel/
