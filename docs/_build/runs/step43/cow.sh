# setup: make
# timeout: 120
# ---
sed -i 's/^            spin_lock(cow_lock(old));$/            ;/; s/^            spin_unlock(cow_lock(old));$/            ;/; s/^    spin_lock(cow_lock(frame));$/    ;/; s/^    spin_unlock(cow_lock(frame));$/    ;/' kernel/paging.c
git diff --stat kernel/paging.c
make > /dev/null 2>&1
scripts/qemu-check.sh -c 2 -n none -t 40 -k tests/until-init.keys -l build/x.log tests/smp-hotplug.expect > /dev/null
tr -d "\r" < build/x.log | grep -a "split:\|smaller locks"
git checkout -q kernel/
