# rev: WT
# ---
mkdir -p /tmp/s4
i686-elf-gcc -ffreestanding -O2 -c -o /tmp/s4/cdecl.o docs/examples/step04/cdecl.c
i686-elf-objdump -dr --no-show-raw-insn /tmp/s4/cdecl.o | grep -A22 '<add3>:'
