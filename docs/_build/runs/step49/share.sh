# setup: make
# timeout: 200
# ---
scripts/qemu-check.sh -t 90 -k tests/thread.keys -l build/x.log tests/thread.expect | tail -1
tr -d '\r' < build/x.log | sed -n '/^vibeOS> run threads/,/^threads exited/p'
