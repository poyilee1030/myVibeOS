# setup: make
# timeout: 60
# ---
(sleep 3; printf 'info mem\ninfo tlb\nx /4xw 0xe0000000\nx /4xw 0xe0000020\nx /4xw 0xe0002720\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log -monitor stdio > build/mon.log 2>&1
grep -a -E '^00000000e0[0-9a-f]{6}-' build/mon.log
grep -a -E '^00000000e000[0-9a-f]{4}: 0000' build/mon.log
grep -a -E '^00000000e000[0-9a-f]{4}: 0x' build/mon.log
