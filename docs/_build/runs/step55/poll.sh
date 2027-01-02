# setup: make
# timeout: 200
# ---
scripts/qemu-check.sh -t 90 -n none -c 2 -k tests/poll.keys -l build/serial-poll.log tests/poll.expect
grep -a '^poll: ' build/serial-poll.log | tr -d '\r' | head -14
