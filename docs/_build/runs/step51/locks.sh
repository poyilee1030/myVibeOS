# setup: make
# timeout: 200
# ---
printf '%s\n' 'waitfor vibeOS> ' 'enter run locks' 'waitfor locks exited' 'waitfor vibeOS> ' quit > build/x.keys
echo 'locks: all as expected' > build/x.expect
scripts/qemu-check.sh -t 90 -n none -c 2 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> run locks/,/^locks exited/p'
