# setup: make
# timeout: 200
# ---
sed -i '/^        close(rq\[1\]);$/d' user/desk.c
git diff --stat user/ | tail -1
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter desk wintest:crash clock' 'waitfor desk: ready' 'sleep 2' 'sendkey f5' 'waitfor scratch' 'sendkey f12' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep '^ring 3 fault\|^desk: [0-9]' | tail -2 | cut -d';' -f1 | cut -c1-70
git checkout -q user/
