# rev: WT
# ---
mkdir -p /tmp/s0
gcc -ffreestanding -c -o /tmp/s0/fs-host.o docs/examples/step00/freestanding.c
i686-elf-gcc -ffreestanding -c -o /tmp/s0/fs-cross.o docs/examples/step00/freestanding.c
readelf -h /tmp/s0/fs-host.o | grep -E 'Class|Machine'
readelf -h /tmp/s0/fs-cross.o | grep -E 'Class|Machine'
ls "$(i686-elf-gcc -print-file-name=include)" | grep -v intrin
echo '#include <string.h>' | i686-elf-gcc -ffreestanding -x c -c -o /dev/null -
