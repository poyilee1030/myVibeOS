# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/vm.c'
s = open(p).read()
old = '    if (!a || (write'
assert old in s
s = s.replace(old, '''    static const struct vm_area any = { USER_SPACE_START, USER_SPACE_END, VM_WRITE };
    if (!a && vm) a = &any;                        /* 實驗：不管有沒有答應過，都配 */
''' + old)
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -t 50 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | sed -n '/^write(1, unmapped/p;/^vm: read() across/p;/^vm: 80000/,/^.test. FAIL: vm/p'
git checkout kernel/
