# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/pipe.c'
s = open(p).read()
old = '    wake_all(&p->readers);\n    wake_all(&p->writers);\n    if'
assert old in s
open(p, 'w').write(s.replace(old, '    /* 實驗：關掉一端，沒有叫醒另一端 */\n    if'))
PY
make > /dev/null 2>&1
echo '[test] PASS: pipe' > build/x.expect
scripts/qemu-check.sh -t 16 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^pipe: pipe()/,$p' | head -n 6
git checkout kernel/pipe.c
