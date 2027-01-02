# setup: make
# timeout: 200
# ---
printf '%s\n' 'waitfor vibeOS> ' 'enter threads stuck' 'waitfor press Ctrl+C' 'sleep 1' 'sendkey ctrl-c' 'waitfor vibeOS> ' 'enter ps' 'waitfor SHELL.ELF' 'waitfor vibeOS> ' quit > build/x.keys
echo '[test] PASS: threads' > build/x.expect
scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> threads stuck/,$p' | sed '$d'
