# setup: make
# timeout: 60
# ---
(sleep 3; printf 'info pic\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio > build/mon.log 2>&1
grep -a -E '^pic[01]:' build/mon.log
