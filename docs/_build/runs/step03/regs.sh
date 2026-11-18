# setup: make
# timeout: 60
# ---
(sleep 2; printf 'info registers\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio > build/mon.log 2>&1
grep -a -E '^(EIP|CS |DS |SS |GDT|CR0)' build/mon.log
