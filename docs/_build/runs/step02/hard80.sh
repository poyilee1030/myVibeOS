# timeout: 60
# ---
sed -i 's/movb    boot_drive, %dl     \/\* DL：/movb    $0x80, %dl          \/* DL：/' boot/boot.S
grep -n 'movb    $0x80, %dl' boot/boot.S
make > /dev/null
timeout 3 qemu-system-x86_64 -drive if=floppy,format=raw,file=build/os.img -boot a -nographic > build/boot.log 2>&1
grep -a -E 'Booting|Stage' build/boot.log
git checkout boot/boot.S
