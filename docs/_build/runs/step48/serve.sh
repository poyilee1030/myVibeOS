# setup: make
# timeout: 200
# ---
printf '%s\n' 'waitfor vibeOS> ' 'enter tcp serve' 'waitfor tcp: all of it' 'waitfor vibeOS> ' 'enter netstat' 'waitfor vibeOS> ' 'sleep 1' quit > build/x.keys
echo '[test] PASS: socket' > build/x.expect
scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> tcp serve/,$p' | sed '$d'
