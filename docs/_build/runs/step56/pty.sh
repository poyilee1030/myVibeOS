# setup: make
# timeout: 200
# ---
printf '%s\n' 'waitfor vibeOS> ' 'enter ptytest' 'waitfor vibeOS> ' quit > build/x.keys
echo 'pty: all as expected' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect
grep -a '^pty: ' build/x.log | tr -d '\r'
