# setup: make
# timeout: 200
# ---
sed -i 's/        if (changes == seen) {/        if (1) {                                \/* 實驗：不再看一次 *\//' kernel/poll.c
git diff --stat kernel/ | tail -1
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter poll' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 150 -n none -c 4 -k build/x.keys -l build/x.log build/x.expect > /dev/null
grep -a 'times the writer' build/x.log | tr -d '\r'
git checkout -q kernel/
