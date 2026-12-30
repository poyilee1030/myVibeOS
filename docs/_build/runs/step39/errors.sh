# setup: make
# timeout: 90
# ---
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | grep -a "write errors"
