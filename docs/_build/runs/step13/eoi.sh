# setup: make
# timeout: 90
# ---
python3 - kernel/irq.c <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
eoi = "    pic_send_eoi(irq);\n"
sched = "    if (sched_need_resched()) {\n        schedule();\n    }\n"
assert eoi in s and sched in s
s = s.replace(sched, "").replace(eoi, "    /* 實驗：先換 task、後送 EOI */\n" + sched + eoi)
open(p, "w").write(s)
PY
make > /dev/null 2>&1
printf 'sleep 4\ninfo pic\ninfo registers\n' > build/x.keys
echo 'PASS: tasks' > build/x.expect
scripts/qemu-check.sh -t 6 -k build/x.keys -l build/x.log build/x.expect | head -n 1
grep -a '^\[test\]' build/x.log | tail -n 2
grep -a -o 'pic0: irr=[0-9a-f]* imr=[0-9a-f]* isr=[0-9a-f]*' build/x.monitor.log
grep -a -o 'EIP=[0-9a-f]* EFL=[0-9a-f]*' build/x.monitor.log
i686-elf-nm build/stage2.elf | grep -w -e task_c -e task_d
git checkout kernel/irq.c
