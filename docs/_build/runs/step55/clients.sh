# setup: make
# timeout: 200
# ---
scripts/qemu-check.sh -t 110 -n none -k tests/clients.keys -l build/serial-clients.log tests/clients.expect
python3 scripts/screen-check.py tests/clients.screen build/serial-clients.log
grep -a '^desk: ' build/serial-clients.log | tr -d '\r' | cut -d';' -f1,4
