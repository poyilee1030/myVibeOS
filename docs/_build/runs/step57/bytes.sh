# setup: make
# timeout: 200
# ---
printf '%s\n' 'waitfor vibeOS> ' 'enter edit notes.txt' 'waitfor quit' 'sleep 0.3' 'sendkey down' 'sleep 0.3' 'type x' 'sleep 0.3' quit > build/x.keys
echo 'notes.txt' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
tail -c 190 build/x.log | cat -v | sed 's/\^\[/\n&/g' | tail -n +3
