# setup: make
# timeout: 200
# ---
try() {
    make > /dev/null 2>&1
    printf '%s\n' 'waitfor vibeOS> ' 'enter desk' 'waitfor desk: ready' 'sleep 1.5' 'sendkey f5' 'waitfor scratch' 'enter help' 'sleep 2' 'sendkey f5' 'waitfor scratch' 'sleep 0.3' 'sendkey f12' 'waitfor vibeOS> ' quit > build/x.keys
    echo 'vibeOS> ' > build/x.expect
    scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
    grep -a '^desk: 2' build/x.log | tr -d '\r'
}
try
sed -i 's/put(buf\[i\]);/{ put(buf[i]); draw(); }/' user/term.c
git diff --stat user/ | tail -1
try
git checkout -q user/
