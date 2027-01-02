# setup: make
# timeout: 200
# ---
make cc-test > /dev/null 2>&1
cat > /tmp/s.c <<'C'
int f(int *p, int i) { return p[i]; }
int g(char *p, int i) { return p[i]; }
int main() { return 0; }
C
build/host/cc_host /tmp/s.c /tmp/s.elf
objdump -D -b binary -m i386 --adjust-vma=0x40000000 --start-address=0x400000c7 /tmp/s.elf | sed 1,7d | cut -f2- | tr '\t' ' ' | awk '/leave/ && ++n % 2 { print "---"; on = 0 } /push   %ebp/ { on = 1 } on && n < 4' | grep -v 'ebp$\|%esp,%ebp\|sub  ' | head -19
