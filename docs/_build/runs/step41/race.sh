# setup: make
# timeout: 90
# ---
scripts/qemu-check.sh -c 2 -n none -t 60 -k tests/smp.keys -l build/x.log tests/smp.expect
tr -d "\r" < build/x.log | grep -a "^\[test\] locks\|: locks"
