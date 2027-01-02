# setup: make
# timeout: 200
# ---
sed -i 's/max(a.x + a.w, b.x + b.w) - x, max(a.y + a.h, b.y + b.h) - y };/max(a.x + a.w, b.x + b.w) - x - 1, max(a.y + a.h, b.y + b.h) - y - 1 };/' user/desk.c
git diff --stat user/ | tail -1
make > /dev/null 2>&1
scripts/qemu-check.sh -t 110 -n none -k tests/desk.keys -l build/serial-desk.log tests/desk.expect > /dev/null
grep -a '^desk: [0-9]' build/serial-desk.log | tr -d '\r' | cut -d';' -f1,4 | head -4
git checkout -q user/
