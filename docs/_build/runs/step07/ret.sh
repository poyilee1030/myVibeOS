# timeout: 60
# ---
sed -i 's/^    iret                        \/\*/    ret                         \/*/' kernel/isr_stubs.S
grep -n '^    ret  ' kernel/isr_stubs.S
make > /dev/null
TICKS=$(nm build/stage2.elf | awk '$3 == "ticks" {print $1}')
(sleep 4; printf 'xp /1dw 0x%s\ninfo registers\nquit\n' "$TICKS") | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log -monitor stdio > build/mon.log 2>&1
tail -n 1 build/serial.log
grep -a -E '^0000|^EIP' build/mon.log
git checkout kernel/isr_stubs.S
