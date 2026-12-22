# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'user/shell.c'
s = open(p).read()
old = '    foreground(me);\n    after_interrupt(stopped'
assert old in s
open(p, 'w').write(s.replace(old, '    /* 實驗：跑完忘了把前景換回來 */\n    after_interrupt(stopped'))
PY
make > /dev/null 2>&1
printf 'waitfor vibeOS> \nsendkey l\nsendkey o\nsendkey o\nsendkey p\nsendkey ret\nwaitfor press\nsendkey ctrl-c\nwaitfor vibeOS> \nsendkey l\nsendkey s\nsleep 0.5\nsendkey ctrl-c\nsleep 0.5\nsendkey p\nsendkey s\nsendkey ret\nsleep 1\nquit\n' > build/x.keys
printf 'vibeOS> ls\nvibeOS> ps\n' > build/x.expect
scripts/qemu-check.sh -t 30 -k build/x.keys -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^vibeOS> loop/,$p'
git checkout user/shell.c
