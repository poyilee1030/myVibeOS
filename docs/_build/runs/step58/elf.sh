# setup: make
# timeout: 200
# ---
make cc-test > /dev/null 2>&1
cat > /tmp/h.c <<'C'
int main() {
    syscall(1, 1, "hello\n", 6);
    return 0;
}
C
build/host/cc_host /tmp/h.c /tmp/h.elf
readelf -hW /tmp/h.elf | grep 'Type:\|Machine:\|Entry\|Number of prog'
readelf -lW /tmp/h.elf | grep 'Type \|LOAD'
xxd -s -8 /tmp/h.elf
ls -l /tmp/h.elf | cut -d' ' -f5
