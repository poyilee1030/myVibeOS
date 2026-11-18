# rev: WT
# ---
mkdir -p /tmp/pa
i686-elf-as -o /tmp/pa/memops.o docs/examples/pa/memops.S
i686-elf-ld -Ttext=0x7E00 -o /tmp/pa/memops.elf /tmp/pa/memops.o
i686-elf-objdump -d -M intel /tmp/pa/memops.elf
