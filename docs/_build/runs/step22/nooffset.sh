# setup: make
# timeout: 60
# ---
sed -i 's|^    return ata_read(FS_LBA + lba, count, buf);.*|    return ata_read(lba, count, buf);   /* 實驗：忘了加上分割區的位移 */|' kernel/disk.c
grep -q '實驗' kernel/disk.c || { echo 'sed 沒有改到 disk.c'; exit 1; }
make > /dev/null 2>&1
echo '[test] PASS: fat' > build/x.expect
scripts/qemu-check.sh -t 15 -l build/x.log build/x.expect | head -n 1
grep -a -E '^(disk|fat):|FAIL: fat' build/x.log | tr -d '\r'
git checkout kernel/disk.c
