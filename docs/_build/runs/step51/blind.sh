# setup: make
# timeout: 200
# ---
sed -i 's/    if (\*(volatile uint32_t \*)addr != val) {/    if (0) {                                 \/* 實驗：不看值，直接睡 *\//' kernel/futex.c
grep -c '實驗' kernel/futex.c
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter run locks' 'waitfor some are lost' 'sleep 10' 'sendkey ctrl-c' 'waitfor exited' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 90 -n none -c 2 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> run locks/,/exited/p'
git checkout -q kernel/
