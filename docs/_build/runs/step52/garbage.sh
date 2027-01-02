# setup: make
# timeout: 200
# ---
sed -i 's|^        font(1);|        /* font(1); 實驗：不還原字型 */|' kernel/screen.c
grep -c '實驗' kernel/screen.c
make > /dev/null 2>&1
scripts/qemu-check.sh -t 90 -n none -k tests/gfx.keys -l build/serial-gfx.log tests/gfx.expect
python3 scripts/screen-check.py tests/gfx.screen build/serial-gfx.log | head -6 | cut -c1-90
git checkout -q kernel/
