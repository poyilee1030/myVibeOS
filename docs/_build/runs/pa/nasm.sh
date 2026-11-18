# rev: WT
# ---
mkdir -p /tmp/pa
nasm -f bin -o /tmp/pa/first-nasm.bin docs/examples/pa/first.asm
i686-elf-as -o /tmp/pa/first.o docs/examples/pa/first.S
i686-elf-objcopy -O binary /tmp/pa/first.o /tmp/pa/first-gas.bin
xxd /tmp/pa/first-nasm.bin
xxd /tmp/pa/first-gas.bin
cmp /tmp/pa/first-nasm.bin /tmp/pa/first-gas.bin && echo "兩個檔案逐 byte 相同"
