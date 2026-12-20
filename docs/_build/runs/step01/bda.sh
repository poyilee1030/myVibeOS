# timeout: 60
# ---
make > /dev/null
(sleep 2; printf 'xp /1hx 0x413\nxp /1hx 0x40e\nxp /2xb 0x7dfe\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/boot.bin -display none -monitor stdio > build/mon.log 2>&1
grep ': 0x' build/mon.log
