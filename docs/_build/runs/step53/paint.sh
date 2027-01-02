# setup: make
# timeout: 200
# ---
scripts/qemu-check.sh -t 90 -n none -k tests/paint.keys -l build/serial-paint.log tests/paint.expect
python3 scripts/screen-check.py tests/paint.screen build/serial-paint.log
grep -a '^mouse:' build/serial-paint.log
grep -a '^paint: at' build/serial-paint.log
