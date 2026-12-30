# setup: make
# timeout: 90
# ---
python3 - <<'PY'
p = 'kernel/paging.c'
s = open(p).read()
old = '[PT_INDEX(virt)] = pte;\n    if (read_cr3() == pd) {'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, old.replace('read_cr3() == pd', '0')))   # 改了 PTE，不清 TLB
PY
make > /dev/null 2>&1
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -m 8 -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | sed -n '/^.test. swap: the kernel/,/FAIL: swap/p'
git checkout kernel/
