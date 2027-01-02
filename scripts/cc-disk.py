#!/usr/bin/env python3
"""cc-disk.py — 做一份測編譯器用的硬碟（Step 58）

用法：python3 scripts/cc-disk.py build/cc.img        由 Makefile 呼叫（make build/cc.img）

  和 build/os.img 一樣，檔案系統裡多了 /CCTEST.ELF 與 /T：tests/cc 的每個程式一個 .C，加上 gcc 編的 .ELF；
  還有亂數產生的 R1.C、R2.C…，答案寫在同名的 .TXT。種子固定，每次都一樣。
"""
import glob
import os
import random
import subprocess
import sys
import tempfile

import cc_gen
import fsck


def main():
    img = bytearray(open("build/os.img", "rb").read())
    start = fsck.find_fs(img) * fsck.SECTOR
    total = int.from_bytes(img[start + 19:start + 21], "little")
    with tempfile.TemporaryDirectory() as d:
        def add(name, data):
            os.makedirs(os.path.dirname(f"{d}/fs/{name}"), exist_ok=True)
            with open(f"{d}/fs/{name}", "wb") as f:
                f.write(data if isinstance(data, bytes) else data.encode())

        for name, data in fsck.tree(img).items():
            if data is not None:
                add(name, data)
        add("CCTEST.ELF", open("build/cctest.elf", "rb").read())
        for path in sorted(glob.glob("build/cc/*.elf")):
            name = os.path.basename(path)[:-4]
            add(f"T/{name.upper()}.C", open(f"build/cc/{name}.c", "rb").read())
            add(f"T/{name.upper()}.ELF", open(path, "rb").read())
        nest = "(" * 90 + "1" + " + 1)" * 90                 # 巢狀很深：編譯器在 64 KB 的堆疊上遞迴，不能撞到底
        add("T/NEST.C", cc_gen.LIB + "int main() {\n    putn(" + nest + ");\n    " + "{" * 90 + "putn(7);" + "}" * 90 + "\n}\n")
        add("T/NEST.TXT", "0\n917")
        rnd, n = random.Random(58), 0
        while n < 12:
            source, answer, code = cc_gen.program(rnd)
            if len(source) < 6000 and len(answer) > 100:
                n += 1
                add(f"T/R{n}.C", source)
                add(f"T/R{n}.TXT", f"{code}\n{answer}")
        subprocess.run([sys.executable, "scripts/mkfat.py", f"{d}/fs", f"{d}/fs.img", str(total)], check=True, stdout=subprocess.DEVNULL)
        new = open(f"{d}/fs.img", "rb").read()
    img[start:start + len(new)] = new
    with open(sys.argv[1], "wb") as f:
        f.write(img)


main()
