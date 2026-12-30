#!/usr/bin/env python3
"""badelf.py — 從一個正常的 ELF 做出壞掉的，給 Step 17 的 loader 測試（只用 Python 標準函式庫）

  python3 scripts/badelf.py magic build/hello.elf build/bad.elf   # 第一個 byte 改掉：不是 ELF
  python3 scripts/badelf.py vaddr build/hello.elf build/evil.elf  # 第一個 PT_LOAD 段的 p_vaddr 改成 0x00100000（kernel 的頁）
  python3 scripts/badelf.py share build/counter.elf build/share.elf  # 第二個 PT_LOAD 段搬到第一個段的最後一頁裡（Step 34：一頁只能屬於一段）
"""
import struct
import sys


def main():
    kind, src, out = sys.argv[1:4]
    b = bytearray(open(src, "rb").read())
    if kind == "magic":
        b[0] = 0x00
    elif kind in ("vaddr", "share"):
        phoff, = struct.unpack_from("<I", b, 28)
        phentsize, phnum = struct.unpack_from("<HH", b, 42)
        heads = [phoff + i * phentsize for i in range(phnum)]
        load = [off for off in heads if struct.unpack_from("<I", b, off)[0] == 1]   # PT_LOAD
        if len(load) < (2 if kind == "share" else 1):
            sys.exit("badelf: not enough PT_LOAD segments")
        if kind == "vaddr":
            struct.pack_into("<I", b, load[0] + 8, 0x00100000)     # p_vaddr
        else:
            vaddr, = struct.unpack_from("<I", b, load[0] + 8)
            memsz, = struct.unpack_from("<I", b, load[0] + 20)
            page = (vaddr + memsz - 1) & ~0xFFF
            struct.pack_into("<I", b, load[1] + 8, page + 0xF00)   # 位元組不重疊，頁重疊
    else:
        sys.exit("usage: badelf.py magic|vaddr|share <in.elf> <out.elf>")
    open(out, "wb").write(b)


if __name__ == "__main__":
    main()
