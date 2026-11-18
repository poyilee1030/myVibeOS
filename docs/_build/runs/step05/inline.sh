# setup: make
# ---
i686-elf-objdump -d build/vga.o | grep -B3 -A1 -m2 'out '
i686-elf-objdump -d build/serial.o | grep -m3 -E 'mov +\$0x3f[89a-f],%e?dx|out '
