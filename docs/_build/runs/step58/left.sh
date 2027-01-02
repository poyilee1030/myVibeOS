# setup: make
# timeout: 200
# ---
cat > /tmp/a.c <<'C'
int main() { return 20 - 5 - 3; }
C
try() {
    make cc-test > /dev/null 2>&1
    build/host/cc_host /tmp/a.c /tmp/a.elf
    python3 - <<'P'
import importlib.util, re, subprocess
d = open("/tmp/a.elf", "rb").read()
asm = subprocess.run("objdump -D -b binary -m i386 /tmp/a.elf --start-address=0x90", shell=True, capture_output=True, text=True).stdout
code = [l.split("\t")[-1].split() for l in asm.split("\n")[7:] if "\t" in l]
print(";  ".join(" ".join(c) for c in code[:code.index(["leave"])]))
P
}
try
sed -i '/push %eax \*\/$/,/value();/s/binary(binaries\[i\].level + 1);/binary(binaries[i].level);/' user/cc.c
git diff user/cc.c | grep '^[-+] '
try
git checkout -q user/
