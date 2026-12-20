#!/usr/bin/env python3
"""badelf.py — 從一個正常的 ELF 做出兩個壞掉的，給 Step 17 的 loader 測試（只用 Python 標準函式庫）

  python3 scripts/badelf.py magic build/hello.elf build/bad.elf   # 第一個 byte 改掉：不是 ELF
  python3 scripts/badelf.py vaddr build/hello.elf build/evil.elf  # 第一個 PT_LOAD 段的 p_vaddr 改成 0x00100000（kernel 的頁）
"""
import struct
import sys


def main():
    kind, src, out = sys.argv[1:4]
    b = bytearray(open(src, "rb").read())
    if kind == "magic":
        b[0] = 0x00
    elif kind == "vaddr":
        phoff, = struct.unpack_from("<I", b, 28)
        phentsize, phnum = struct.unpack_from("<HH", b, 42)
        for i in range(phnum):
            off = phoff + i * phentsize
            if struct.unpack_from("<I", b, off)[0] == 1:          # PT_LOAD
                struct.pack_into("<I", b, off + 8, 0x00100000)     # p_vaddr
                break
        else:
            sys.exit("badelf: no PT_LOAD segment")
    else:
        sys.exit("usage: badelf.py magic|vaddr <in.elf> <out.elf>")
    open(out, "wb").write(b)


if __name__ == "__main__":
    main()
