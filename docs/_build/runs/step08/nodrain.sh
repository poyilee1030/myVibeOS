# timeout: 60
# ---
sed -i 's/^    uint8_t sc = inb(KBD_DATA); .*$/    uint8_t sc = 0; return;  \/\/ 實驗：不讀 port 0x60/' kernel/keyboard.c
make > /dev/null 2>&1
(sleep 3; printf 'sendkey a\n'; sleep 0.5; printf 'sendkey b\n'; sleep 0.5; printf 'sendkey c\n'; sleep 1; printf 'info irq\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log -monitor stdio > build/mon.log 2>&1
tail -n 1 build/serial.log; echo
grep -a -A2 'isa-i8259' build/mon.log
git checkout kernel/keyboard.c
