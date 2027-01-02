# setup: make
# timeout: 200
# ---
sed -i 's/signal_group(p->tty.foreground, SIGINT);/signal_group(console_tty.foreground, SIGINT);/' kernel/pty.c
git diff --stat kernel/ | tail -1
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter ptytest' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> ptytest/,$p'
git checkout -q kernel/
