# setup: make
# timeout: 120
# ---
show() { scripts/qemu-check.sh -c 2 -n none -t 40 -k tests/until-init.keys -l build/x.log tests/smp-hotplug.expect > /dev/null
         tr -d '\r' < build/x.log | grep -a "kernel page unmapped"; }
show
sed -i 's/^        klock_stop_others();$/        ;/' kernel/paging.c               # 只清自己的 TLB
git diff --stat kernel/paging.c
make > /dev/null 2>&1
show
git checkout -q kernel/
