# timeout: 60
# ---
sed -i 's/^\.set KERNEL_SECTORS, 2 /.set KERNEL_SECTORS, 1 /' boot/boot.S
grep -n 'set KERNEL_SECTORS' boot/boot.S
make > /dev/null
timeout 3 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic > build/boot.log 2>&1
grep -a 'Stage' build/boot.log
(sleep 2; printf 'xp /16xb 0x8000\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio > build/mon.log 2>&1
grep ': 0x' build/mon.log
git checkout boot/boot.S
