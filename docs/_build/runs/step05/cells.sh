# setup: make
# timeout: 60
# ---
(sleep 2; printf 'xp /16xb 0xb8000\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio > build/mon.log 2>&1
grep -a ': 0x' build/mon.log
