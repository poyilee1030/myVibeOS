# setup: make
# timeout: 60
# ---
(sleep 3; printf 'sendkey a\n'; sleep 1; printf 'info pic\ninfo irq\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log -monitor stdio > build/mon.log 2>&1
tail -n 2 build/serial.log; echo
grep -a '^pic0:' build/mon.log
grep -a -A2 'isa-i8259' build/mon.log
