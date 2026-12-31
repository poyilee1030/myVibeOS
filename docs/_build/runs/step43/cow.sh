# setup: make
# timeout: 120
# ---
sed -i 's/^ *spin_lock(cow_lock([a-z]*));/    ;/; s/^ *spin_unlock(cow_lock([a-z]*));/    ;/' kernel/paging.c      # 四行都拿掉
git diff --stat kernel/paging.c
make > /dev/null 2>&1
scripts/qemu-check.sh -c 2 -n none -t 40 -k tests/until-init.keys -l build/x.log tests/smp-hotplug.expect > /dev/null
tr -d "\r" < build/x.log | grep -a "shared page\|smaller locks"
git checkout -q kernel/
