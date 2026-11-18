# setup: make
# timeout: 60
# ---
IDT=$(nm build/stage2.elf | awk '$3 == "idt" {print $1}')
nm -n build/stage2.elf | grep -E ' (idt|isr0|isr3|isr8)$'
(sleep 2; printf 'info registers\nxp /32xb 0x%s\nquit\n' "$IDT") | qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio > build/mon.log 2>&1
grep -a -E '^IDT|: 0x' build/mon.log
