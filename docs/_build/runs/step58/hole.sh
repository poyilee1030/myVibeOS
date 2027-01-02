# setup: make
# timeout: 200
# ---
make cc-test > /dev/null 2>&1
cat > /tmp/b.c <<'C'
int main() {
    int a = 5;
    if (a) a = 1;
    return a;
}
C
build/host/cc_host /tmp/b.c /tmp/b.elf
objdump -D -b binary -m i386 --adjust-vma=0x40000000 --start-address=0x4000009b --stop-address=0x400000c2 /tmp/b.elf | sed 1,7d | tr '\t' ' '
