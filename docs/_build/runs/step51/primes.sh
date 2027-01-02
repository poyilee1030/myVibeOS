# setup: make
# timeout: 200
# ---
printf '%s\n' 'waitfor vibeOS> ' 'enter primes' 'waitfor 4 threads took' 'waitfor vibeOS> ' 'enter primes 2000000 greedy' 'waitfor 4 threads took' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 90 -n none -c 4 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> primes/,$p' | sed '$d'
