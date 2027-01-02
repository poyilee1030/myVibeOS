# setup: make
# timeout: 200
# ---
make cc-test > /dev/null 2>&1
cat > /tmp/l.c <<'C'
int n;
int main() {
    for (n = 0; n < 9; n++) n = 5;
    return n;
}
C
build/host/cc_host /tmp/l.c /tmp/l.elf
objdump -D -b binary -m i386 --adjust-vma=0x40000000 --start-address=0x400000d0 /tmp/l.elf | sed 1,7d | tr '\t' ' ' | grep 'cmp\|je\|jmp\|addl\|0x5,\|0x9,\|leave' | head -8
