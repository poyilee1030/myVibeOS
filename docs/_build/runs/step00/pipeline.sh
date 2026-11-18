# rev: WT
# ---
mkdir -p /tmp/s0
i686-elf-gcc -ffreestanding -O2 -save-temps=obj -c -o /tmp/s0/fs.o docs/examples/step00/freestanding.c
ls /tmp/s0/fs.*
grep -A5 '^next:' /tmp/s0/fs.s
