# setup: make
# timeout: 150
# ---
sed -i 's|c = fat_next(c);|c = c + 1;   /* 實驗：不看 FAT，以為檔案是連續的 */|' kernel/fat.c
grep -c '實驗' kernel/fat.c
make > /dev/null 2>&1
scripts/qemu-check.sh -t 45 -k tests/boot.keys -l build/x.log tests/boot.expect | head -n 1
grep -a -E '^\[test\] (read|NOTES)|FAIL: fat' build/x.log | tr -d '\r' | cat -v | cut -c1-72
sed -n '/^vibeOS> cat notes.txt/,/^vibeOS> cat nosuch/p' build/x.log | tr -d '\r' | cat -v | cut -c1-72
git checkout kernel/fat.c
