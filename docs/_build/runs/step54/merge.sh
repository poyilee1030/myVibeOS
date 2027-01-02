# setup: make
# timeout: 200
# ---
grep -n 'area(both) <= area' user/desk.c | cut -c1-90
grep -a 'at 110 100' tests/desk.expect | cut -d';' -f1,3
sed -i 's/area(both) <= area(dirty\[i\]) + area(r) || //' user/desk.c
make > /dev/null 2>&1
scripts/qemu-check.sh -t 110 -n none -k tests/desk.keys -l build/serial-desk.log tests/desk.expect > /dev/null
grep -a 'at 110 100' build/serial-desk.log | tr -d '\r' | cut -d';' -f1,3
git checkout -q user/
