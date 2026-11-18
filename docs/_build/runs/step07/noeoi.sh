# timeout: 60
# ---
sed -i 's/^    pic_send_eoi(irq);$/    \/\/ pic_send_eoi(irq);/' kernel/irq.c
grep -n 'pic_send_eoi(irq)' kernel/irq.c
make > /dev/null
TICKS=$(nm build/stage2.elf | awk '$3 == "ticks" {print $1}')
(sleep 4; printf 'xp /1dw 0x%s\nquit\n' "$TICKS") | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log -monitor stdio > build/mon.log 2>&1
tail -n 2 build/serial.log
grep -a ': ' build/mon.log | grep -a -v QEMU
git checkout kernel/irq.c
