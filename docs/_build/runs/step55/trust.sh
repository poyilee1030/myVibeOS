# setup: make
# timeout: 200
# ---
sed -i 's/struct rect r = common((struct rect){ q->x, q->y, q->w, q->h }, .*$/struct rect r = { q->x, q->y, q->w, q->h };/' user/desk.c
git diff --stat user/ | tail -1
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter desk wintest:lie clock' 'waitfor desk: ready' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> desk/,$p' | sed '$d'
git checkout -q user/
