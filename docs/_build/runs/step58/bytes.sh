# setup: make
# timeout: 200
# ---
make cc-test > /dev/null 2>&1
cat > /tmp/f.c <<'C'
int f(int a, int b) {
    return a - b * 2;
}
int main() {
    return f(50, 4);
}
C
build/host/cc_host /tmp/f.c /tmp/f.elf
objdump -D -b binary -m i386 --adjust-vma=0x40000000 --start-address=0x40000087 --stop-address=0x400000b4 /tmp/f.elf | sed 1,7d | tr '\t' ' '
echo "--- gcc -O2"
i686-elf-gcc -O2 -ffreestanding -fno-pic -fno-asynchronous-unwind-tables -fcf-protection=none -c -o /tmp/f.o /tmp/f.c && objdump -d /tmp/f.o | sed -n '/<f>:/,/ret/p' | sed 1d | tr '\t' ' '
