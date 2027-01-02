#!/usr/bin/env python3
"""edit-check.py — 編輯器的畫面與存下來的檔案（Step 57）

用法：python3 scripts/edit-check.py tests/edit.screen build/serial-edit.log [build/disk.img]

  測試的時候用 QEMU monitor 的 xp 把 0xB8000 的 2000 格讀出來（monitor 的紀錄在 serial-edit.monitor.log），游標的位置從 CRTC 讀。
  每一次讀到的畫面：要和「另外寫的終端機（ansi.py）印完序列埠某一段之後」一模一樣，字、反白、游標都算；
  再看 tests/edit.screen 說的那幾列。最後看關機之後的硬碟上，檔案是不是一個 byte 都不差、有沒有留下暫存檔。
"""
import re
import sys

import fsck
from ansi import Screen


def dumps(path):
    """monitor 的紀錄 → [(2000 格, 游標的格號或 None)]"""
    out, cells = [], []
    for line in open(path, encoding="utf-8", errors="replace"):
        m = re.match(r"^0*b[89][0-9a-f]{3}: (.*)", line)
        if m:
            cells += [int(v, 16) for v in m[1].split()]
            if len(cells) == 2000:
                out.append([cells, []])
                cells = []
        m = re.match(r"portb\[0x03d5\] = (?:0x)?([0-9a-f]+)", line)
        if m:
            out[-1][1].append(int(m[1], 16))
    return [(c, p[0] << 8 | p[1] if len(p) == 2 else None) for c, p in out]


def main():
    spec, logname, disk = sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "build/disk.img"
    log = open(logname, "rb").read().decode("latin-1").replace("\r\n", "\n")
    seen, bad, n = dumps(logname[:-4] + ".monitor.log"), [], 0

    s, at, left = Screen(), 0, list(enumerate(seen, 1))
    for c in log:                                            # 一個字一個字印，直到和下一次讀到的畫面一樣
        s.feed(c)
        while left:
            k, (cells, cursor) = left[0]
            if cursor is not None and cursor != s.y * 80 + s.x:
                break
            if any(cells[i] != (ord(s.rows[i // 80][i % 80]) | (0x7000 if s.reverse[i // 80][i % 80] else 0x0700)) for i in range(1999, -1, -1)):
                break
            left.pop(0)
            break
    for k, _ in left:
        bad.append(f"第 {k} 次讀到的畫面，和序列埠上印的哪一段都對不起來")

    notes = fsck.tree(open("build/os.img", "rb").read())["NOTES.TXT"].decode()
    lines = notes.split("\n")
    edited = "\n".join(lines[:2] + [lines[2] + " changed", "a new line\tx", lines[3][1:]] + lines[5:])
    known = {"notes": notes, "edited": edited, "one": "0123456789" * 5 + "01234567-z"}
    files = fsck.tree(open(disk, "rb").read())
    for line in open(spec, encoding="utf-8"):
        line = line.rstrip("\n")
        if not line.strip() or line.startswith("#"):
            continue
        n += 1
        head, _, tail = line.partition(" | ")
        what, *args = head.split()
        if what in ("row", "reverse", "cursor"):
            if int(args[0]) > len(seen):
                bad.append(f"{line}：沒有讀到第 {args[0]} 次")
                continue
            cells, cursor = seen[int(args[0]) - 1]
        if what == "row":
            got = "".join(chr(c & 255) for c in cells[int(args[1]) * 80:int(args[1]) * 80 + 80])
            if not got.startswith(tail):
                bad.append(f"{line}：看到的是 {got.rstrip()!r}")
        elif what == "reverse":
            if any(c >> 8 != 0x70 for c in cells[int(args[1]) * 80:int(args[1]) * 80 + 80]):
                bad.append(f"{line}：不是整列反白")
        elif what == "cursor":
            if cursor != int(args[2]) * 80 + int(args[1]):
                bad.append(f"{line}：在第 {cursor} 格")
        elif what == "file":
            want, got = eval(tail, known).encode("latin-1"), files.get(args[0])
            if got != want:
                bad.append(f"{args[0]}：內容不對（{None if got is None else len(got)} bytes，應該 {len(want)}）")
        elif what == "gone":
            if args[0] in files:
                bad.append(f"{args[0]} 應該不在了")
        else:
            bad.append(f"看不懂：{line}")
    bad += [f"留下了暫存檔 {f}" for f in files if re.search(r"(^|/)E\d+\.TMP$", f)]
    for b in bad:
        print("FAIL:", b)
    if bad:
        sys.exit(1)
    print(f"PASS: 讀了 {len(seen)} 次畫面都和序列埠印的一樣，{n} 項都對（{spec}）")


main()
