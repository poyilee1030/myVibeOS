# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/keyboard.c'
s = open(p).read()
old = '        signal_foreground(SIGINT);\n'
assert old in s
s = s.replace(old, '        task_exit_with(128 + SIGINT);   /* 實驗：在 IRQ1 裡直接結束「目前的」task */\n')
open(p, 'w').write(s.replace('#include "signal.h"\n', '#include "signal.h"\n#include "task.h"\n'))
PY
make > /dev/null 2>&1
printf 'waitfor vibeOS> \nsendkey c\nsendkey a\nsendkey t\nsendkey ret\nsleep 1\nsendkey ctrl-c\nsleep 2\nquit\n' > build/x.keys
printf 'vibeOS> cat\nvibeOS> \n' > build/x.expect
scripts/qemu-check.sh -t 30 -k build/x.keys -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | sed -n '/^vibeOS> cat/,$p'
git checkout kernel/keyboard.c
