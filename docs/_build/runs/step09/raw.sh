# setup: make
# timeout: 60
# ---
(sleep 3; printf 'xp /1dw 0x500\nxp /6xw 0x508\nxp /6xw 0x568\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log -monitor stdio > build/mon.log 2>&1
grep -a ': 0x\|^0*5[0-9a-f][0-9a-f]:' build/mon.log
