# setup: make
# timeout: 200
# ---
swap() { scripts/qemu-check.sh -c 2 -n none -m 8 -t 90 -k tests/until-init.keys -l build/x.log tests/smp-hotplug.expect > /dev/null
         tr -d '\r' < build/x.log | grep -a "all the time while"; }
swap
sed -i 's/^        task_stop(hand.vm); .*//' kernel/swap.c                 # 不管別顆是不是正在用
git diff --stat kernel/swap.c
make > /dev/null 2>&1
swap
git checkout kernel/
