# setup: make
# timeout: 200
# ---
scripts/qemu-check.sh -t 110 -k tests/term.keys -l build/serial-term.log tests/term.expect
python3 scripts/screen-check.py tests/term.screen build/serial-term.log
