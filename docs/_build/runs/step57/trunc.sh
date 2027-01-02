# setup: make
# timeout: 200
# ---
try() {
    make > /dev/null 2>&1
    printf '%s\n' 'waitfor vibeOS> ' 'enter cat notes.txt notes.txt notes.txt notes.txt > a.txt' 'waitfor vibeOS> ' \
        'enter cat a.txt a.txt > b.txt' 'waitfor vibeOS> ' 'enter cat b.txt b.txt b.txt b.txt b.txt b.txt > c.txt' \
        'waitfor vibeOS> ' 'enter cat c.txt c.txt c.txt > fill.txt' 'waitfor vibeOS> ' 'enter wc b.txt' 'waitfor vibeOS> ' \
        'enter edit b.txt' 'waitfor quit' 'type this line is longer now, and the disk has no room for it. ' \
        'sendkey ctrl-s' 'waitfor NOT SAVED' 'sendkey ctrl-q' 'sendkey n' 'waitfor vibeOS> ' \
        'enter wc b.txt' 'waitfor vibeOS> ' quit > build/x.keys
    echo 'vibeOS> ' > build/x.expect
    scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
    tr -d '\r' < build/x.log | grep -a -o 'NOT SAVED: [a-z ]*\|^[0-9]* [0-9]* [0-9]* b.txt'
}
try
sed -i 's/creat(temp)/creat(path)/; s/r = rename(temp, path)/r = 0/; s/        unlink(temp);/        ;/' user/edit.c
git diff --stat user/ | tail -1
try
git checkout -q user/
