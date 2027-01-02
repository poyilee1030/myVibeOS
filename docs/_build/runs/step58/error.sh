# setup: make
# timeout: 200
# ---
make cc-test > /dev/null 2>&1
cd /tmp
try() { rm -f x.elf; printf "$1" > x.c; "$OLDPWD"/build/host/cc_host x.c x.elf; echo "exit code $?, $(ls x.elf 2>/dev/null || echo no x.elf)"; }
try 'int main() {\n    int a = 1\n    return a;\n}\n'
try 'int main() {\n    int a;\n    b = 3;\n    return a;\n}\n'
try 'int main() {\n    for (;;) { }\n}\n'
