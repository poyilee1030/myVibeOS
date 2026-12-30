# setup: make
# timeout: 90
# ---
python3 - <<'PY'
p = 'kernel/pipe.c'
s = open(p).read()
old = '''        if (!user_range_ok(ubuf + done, want, 0)) {   /* 也是先準備好，再看環 */
            return done ? (int)done : -EFAULT;
        }
'''
assert old in s
s = s.replace(old, '')                                  # 先算好寫在環的哪裡，抄的時候才發現那一頁還沒進來
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -t 50 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | grep '^mmap: two writers'
git checkout kernel/
