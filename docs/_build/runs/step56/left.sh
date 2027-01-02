# setup: make
# timeout: 200
# ---
try() {
    make > /dev/null 2>&1
    printf '%s\n' 'waitfor vibeOS> ' 'enter desk' 'waitfor desk: ready' 'sleep 1.5' 'enter loop' 'sleep 0.7' 'sendkey f12' 'waitfor vibeOS> ' 'enter ps' 'waitfor vibeOS> ' quit > build/x.keys
    echo 'vibeOS> ' > build/x.expect
    scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
    tr -d '\r' < build/x.log | sed -n '/^vibeOS> ps/,$p' | sed '$d'
}
try
sed -i 's/for (int i = 3; i < 32; i++) close(i);/for (int i = 3; i < 32; i++) if (i != p[0]) close(i);/' user/term.c
git diff --stat user/ | tail -1
try
git checkout -q user/
