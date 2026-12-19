# setup: make
# timeout: 90
# ---
printf 'sleep 3\nsendkey e\nsendkey c\nsendkey h\nsendkey o\nsendkey spc\nsendkey a\nsendkey b\nsendkey c\nsendkey x\nsendkey backspace\nsendkey backspace\nsendkey d\nsendkey ret\nsleep 1\nxp /2000hx 0xb8000\n' > build/bs.keys
echo 'shell:' > build/bs.expect
scripts/qemu-check.sh -t 8 -k build/bs.keys -l build/bs.log build/bs.expect > /dev/null
python3 -c 'import re,sys; v=[int(x,16)&255 for m in re.finditer(r"[0-9a-f]{16}: (.*)", open(sys.argv[1]).read()) for x in re.findall(r"0x([0-9a-f]{4})", m.group(1))]; rows=["".join(chr(c) for c in v[i:i+80]).rstrip() for i in range(0,2000,80)]; [print("VGA 第 %d 列：%s" % (i, r)) for i,r in enumerate(rows) if "echo ab" in r or (i and "echo ab" in rows[i-1])]' build/bs.monitor.log
sed -i 's|^                    vga_write("\\b \\b");$|                    vga_putchar(0x08);   /* 實驗：只退格，不蓋掉 */|' kernel/shell.c
grep -q '實驗' kernel/shell.c || { echo 'sed 沒有改到 shell.c'; exit 1; }
make > /dev/null 2>&1
scripts/qemu-check.sh -t 8 -k build/bs.keys -l build/bs.log build/bs.expect > /dev/null
python3 -c 'import re,sys; v=[int(x,16)&255 for m in re.finditer(r"[0-9a-f]{16}: (.*)", open(sys.argv[1]).read()) for x in re.findall(r"0x([0-9a-f]{4})", m.group(1))]; rows=["".join(chr(c) for c in v[i:i+80]).rstrip() for i in range(0,2000,80)]; [print("VGA 第 %d 列：%s" % (i, r)) for i,r in enumerate(rows) if "echo ab" in r or (i and "echo ab" in rows[i-1])]' build/bs.monitor.log
git checkout kernel/shell.c
