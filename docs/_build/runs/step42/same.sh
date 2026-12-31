# setup: make
# timeout: 120
# ---
sed -i 's/if (t->state == TASK_READY && (t != &task0/if ((t->state == TASK_READY || t->state == TASK_RUNNING) \&\& t != prev \&\& (t != \&task0/' kernel/task.c   # 正在別顆上跑的也挑
git diff --stat kernel/task.c
make > /dev/null 2>&1
scripts/qemu-check.sh -c 2 -n none -t 20 -k tests/until-init.keys -l build/x.log tests/smp-hotplug.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^smp: 2/,$p' | cut -c1-100 | head -12
git checkout kernel/
