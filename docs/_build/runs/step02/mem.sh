# setup: make
# timeout: 60
# ---
xxd -l 16 build/stage2.bin
(sleep 2; printf 'xp /16xb 0x7e00\nxp /16xb 0x8000\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio > build/mon.log 2>&1
grep ': 0x' build/mon.log
