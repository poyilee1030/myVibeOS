# setup: make
# timeout: 90
# ---
scripts/qemu-check.sh -c 2 -n none -t 60 -k tests/smp.keys -l build/x.log tests/smp.expect | tail -1
tr -d "\r" < build/x.log | grep -a "^two:\|own clock\|is called"
tr -d "\r" < build/x.log | sed -n '/vibeOS> ps/,/^vibeOS> loop/p' | sed '$d'
