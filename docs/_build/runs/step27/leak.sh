# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'user/shell.c'
s = open(p).read()
old = '        if (p[1] >= 0) close(p[1]);\n'
assert old in s
open(p, 'w').write(s.replace(old, '        /* 實驗：shell 忘了關自己那一份寫端 */\n'))
PY
make > /dev/null 2>&1
printf 'sleep 9\nsendkey c\nsendkey a\nsendkey t\nsendkey spc\nsendkey n\nsendkey o\nsendkey t\nsendkey e\nsendkey s\nsendkey dot\nsendkey t\nsendkey x\nsendkey t\nsendkey spc\nsendkey shift-backslash\nsendkey spc\nsendkey w\nsendkey c\nsendkey ret\n' > build/x.keys
echo '30 335 1600' > build/x.expect
scripts/qemu-check.sh -t 18 -k build/x.keys -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^vibeOS> cat/,$p' | head -n 3
git checkout user/shell.c
