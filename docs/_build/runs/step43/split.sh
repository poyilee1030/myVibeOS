# setup: make
# timeout: 90
# ---
scripts/qemu-check.sh -c 2 -n none -t 60 -k tests/until-init.keys -l build/x.log tests/smp-hotplug.expect > /dev/null
tr -d "\r" < build/x.log | grep -a "^busy\|split:"
