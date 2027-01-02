# setup: make
# timeout: 200
# ---
make cc-test > /dev/null 2>&1
cat > /tmp/p.c <<'C'
int table[3] = { 10, 20, 30 };
int big[50000];
int main() {
    big[0] = table[1];
    return syscall(1, 1, "hi\n", 3);
}
C
build/host/cc_host /tmp/p.c /tmp/p.elf
readelf -lW /tmp/p.elf | grep 'Type \|LOAD'
echo "$(stat -c %s /tmp/p.elf) bytes"
sed -i 's/int big\[50000\];/int big[50000] = { 1 };/' /tmp/p.c
build/host/cc_host /tmp/p.c /tmp/p.elf
echo "$(stat -c %s /tmp/p.elf) bytes"
