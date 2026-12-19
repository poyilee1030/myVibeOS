# timeout: 60
# ---
sed -i 's/^    if (released) {$/    if (0) {  \/\/ 實驗：break code 也當成按下/' kernel/keyboard.c
make > /dev/null 2>&1
scripts/qemu-check.sh -t 12 -k tests/boot.keys tests/boot.expect > /dev/null
grep -a -A4 '^> ' build/serial.log
git checkout kernel/keyboard.c
