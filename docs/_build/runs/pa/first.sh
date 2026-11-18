# rev: WT
# ---
mkdir -p /tmp/pa
i686-elf-as -o /tmp/pa/first.o docs/examples/pa/first.S
i686-elf-objdump -d -m i8086 /tmp/pa/first.o
i686-elf-objdump -d -m i8086 -M intel /tmp/pa/first.o
