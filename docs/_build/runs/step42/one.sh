# setup: make
# timeout: 90
# ---
printf 'waitfor vibeOS> \nsendkey t\nsendkey w\nsendkey o\nsendkey ret\nwaitfor vibeOS> \nquit\n' > build/two.keys
scripts/qemu-check.sh -c 1 -n none -t 60 -k build/two.keys -l build/x.log tests/smp-hotplug.expect > /dev/null
tr -d "\r" < build/x.log | sed -n '/vibeOS> two/,$p' | grep -a "two"
