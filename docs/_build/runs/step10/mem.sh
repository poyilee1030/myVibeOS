# setup: make
# timeout: 60
# ---
(sleep 3; printf 'info mem\ninfo registers\nxp /1xw 0x100000\nxp /1xw 0x100c00\nxp /1xw 0x100d00\nxp /2xw 0x103000\nxp /1xw 0x102000\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log -monitor stdio > build/mon.log 2>&1
grep -a -E '^[0-9a-f]{16}-' build/mon.log
grep -a -o -E 'CR0=[0-9a-f]+ CR2=[0-9a-f]+ CR3=[0-9a-f]+' build/mon.log
grep -a -E '^[0-9a-f]{16}: ' build/mon.log
