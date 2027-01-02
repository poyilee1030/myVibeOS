# setup: make
# timeout: 200
# ---
cat > /tmp/c.c <<'C'
int main() {
    char s[4];
    s[0] = 'a';
    s[1] = 'b';
    s[2] = -1;
    s[3] = 0;
    putd(s[0]);
    putc(' ');
    putd(s[2]);
    putc('\n');
    return 0;
}
C
try() {
    make cc-test > /dev/null 2>&1
    build/host/cc_host user/lib.c /tmp/c.c /tmp/c.elf
    python3 - <<'P'
import importlib.util, subprocess, sys
sys.path.insert(0, "scripts")
spec = importlib.util.spec_from_file_location("t", "scripts/cc-test.py")
t = importlib.util.module_from_spec(spec)
spec.loader.exec_module(t)
elf = bytearray(open("/tmp/c.elf", "rb").read())
k = elf.index(bytes.fromhex("b801000000508d85"))                # write 在 myVibeOS 是 1 號，在 Linux 是 4 號
elf[k + 1] = 4
print(t.execute("/tmp", bytes(elf))[1], end="")
P
}
try
sed -i 's/type == CHAR ? "0f be 00" : "8b 00"/type == CHAR ? "8b 00" : "8b 00"/' user/cc.c
git diff --stat user/ | tail -1
try
git checkout -q user/
