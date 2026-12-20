# setup: make
# timeout: 90
# ---
python3 - kernel/task.c <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
ret = "    *--sp = (uint32_t)task_trampoline;  /* task_switch 最後的 ret 跳到這裡 */\n"
edi = "    *--sp = 0;                          /* edi ← esp 指這裡 */\n"
assert ret in s and edi in s
s = s.replace(ret, "").replace(edi, edi + "    *--sp = (uint32_t)task_trampoline;  /* 實驗：放到最下面，會被 pop 進 edi */\n")
open(p, "w").write(s)
PY
make > /dev/null 2>&1
echo 'PASS: tasks' > build/x.expect
scripts/qemu-check.sh -t 6 -l build/x.log build/x.expect | head -n 1
grep -a -m1 -A2 'created A' build/x.log
git checkout kernel/task.c
