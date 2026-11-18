# timeout: 60
# ---
sed -i 's/\. = 0x7C00;/. = 0x0000;/' boot/boot.ld
make > /dev/null
(sleep 2; printf 'xp /8xb 0x20\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/boot.bin -display none -monitor stdio > build/mon.log 2>&1
grep ': 0x' build/mon.log
git checkout boot/boot.ld
