# setup: make
# timeout: 90
# ---
sed -i 's/(w \& 0x000F) | (v << 4)/v << 4/' kernel/fat.c   # 寫奇數項時，沒留住隔壁的 4 個 bit
git diff --stat kernel/fat.c
make > /dev/null 2>&1
printf 'waitfor vibeOS> \nquit\n' > build/x.keys
scripts/qemu-check.sh -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect
python3 scripts/fsck.py build/disk.img | head -4
git checkout kernel/
