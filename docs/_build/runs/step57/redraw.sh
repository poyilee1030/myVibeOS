# setup: make
# timeout: 200
# ---
try() {
    make > /dev/null 2>&1
    printf '%s\n' 'waitfor vibeOS> ' 'enter edit notes.txt' 'waitfor quit' 'type abcdefghijklmnopqrst' 'sleep 0.5' quit > build/x.keys
    echo 'vibeOS> ' > build/x.expect
    scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
    echo "20 keys: $(sed '1,/vibeOS> edit/d' build/x.log | wc -c) bytes to the screen"
}
try
sed -i 's/if (same) return;/(void)same;/' user/edit.c
git diff --stat user/ | tail -1
try
git checkout -q user/
