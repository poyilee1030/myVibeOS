# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/pipe.c'
s = open(p).read()
a, b = '        if (user_pages_in(ubuf + done, want, 1) != 0) {', '        spin_lock(&p->lock);\n'
i = s.index(a)
j = s.index(b, i)
s = s[:i] + b + s[i:j] + s[j + len(b):]            # 先拿 pipe 的鎖，再去準備使用者的頁
open(p, 'w').write(s)
PY
git diff -U0 kernel/pipe.c | grep '^[+-] '
make > /dev/null 2>&1
scripts/qemu-check.sh -c 2 -n none -t 40 -k tests/until-init.keys -l build/x.log tests/smp-hotplug.expect > /dev/null
tr -d "\r" < build/x.log | tail -2
echo
git checkout -q kernel/
