# rev: WT
# setup: mkdir -p /tmp/pa && i686-elf-as -o /tmp/pa/first.o docs/examples/pa/first.S
# ---
i686-elf-objdump -d /tmp/pa/first.o
