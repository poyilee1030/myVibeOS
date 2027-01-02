# setup: make
# timeout: 200
# ---
scripts/qemu-check.sh -t 90 -n none -k tests/gfx.keys -l build/serial-gfx.log tests/gfx.expect
python3 scripts/screen-check.py tests/gfx.screen build/serial-gfx.log
grep -a 'screen:' build/serial-gfx.log
grep -a '^gfx:' build/serial-gfx.log | tail -7 | head -6
