# rev: WT
# ---
mkdir -p /tmp/s0
i686-elf-gcc -ffreestanding -O2 -c -o /tmp/s0/div64.o docs/examples/step00/div64.c
i686-elf-nm /tmp/s0/div64.o
i686-elf-ld -o /tmp/s0/div64.elf /tmp/s0/div64.o
i686-elf-gcc -ffreestanding -nostdlib -o /tmp/s0/div64.elf /tmp/s0/div64.o -lgcc
i686-elf-nm /tmp/s0/div64.elf | grep udivdi3
