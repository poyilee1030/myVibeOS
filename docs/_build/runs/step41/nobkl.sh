# setup: make
# timeout: 120
# ---
sed -i 's/^    spin_\(lock\|unlock\)(&kernel_lock);/    (void)kernel_lock;/' kernel/lock.c            # 大鎖的拿與放都變成什麼都不做
git diff --stat kernel/lock.c
make > /dev/null 2>&1
for i in 1 2 3; do
  echo "== $i"
  scripts/qemu-check.sh -c 2 -n none -t 20 -k tests/until-init.keys -l build/x.log tests/slow-disk.expect > /dev/null
  tr -d '\r' < build/x.log | sed -n '/woken by/,$p' | grep -a -v "^[A-Z]*$" | sed -n '2,3p' | cut -c1-110
done
git checkout kernel/
