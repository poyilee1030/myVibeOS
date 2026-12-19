# setup: make
# timeout: 60
# ---
printf 'sleep 3\nsendkey up\nsendkey caps_lock\nsendkey shift-a\nsendkey a\nsendkey caps_lock\nsendkey ret\n' > build/ext.keys
scripts/qemu-check.sh -t 6 -k build/ext.keys tests/boot.expect > /dev/null
grep -a -A3 '^> ' build/serial.log
