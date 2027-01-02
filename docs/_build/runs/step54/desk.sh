# setup: make
# timeout: 200
# ---
scripts/qemu-check.sh -t 110 -n none -k tests/desk.keys -l build/serial-desk.log tests/desk.expect
python3 scripts/screen-check.py tests/desk.screen build/serial-desk.log
grep -a '^desk: [0-9]' build/serial-desk.log | tr -d '\r' | cut -d';' -f1,3,4
