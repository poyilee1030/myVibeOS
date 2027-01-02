# setup: make
# timeout: 200
# ---
scripts/qemu-check.sh -t 110 -n none -k tests/edit.keys -l build/serial-edit.log tests/edit.expect
python3 scripts/edit-check.py tests/edit.screen build/serial-edit.log
