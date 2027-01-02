#!/usr/bin/env python3
"""screen-check.py — 看 QEMU 的 screendump：指定的點是什麼顏色、指定的地方是什麼字（Step 52）

用法：python3 scripts/screen-check.py <清單> <序列埠紀錄>

清單（tests/*.screen）一行一項，# 開頭是註解：
  text  圖檔 [| 文字]           文字模式的畫面，和「把序列埠紀錄印在 80×25 的終端機上」一格一格比。
                                有「| 文字」的話，只印到紀錄裡出現這段文字為止（從上一項找到的地方往後找；\\n 是換行）
  size  圖檔 寬 高
  pixel 圖檔 x y RRGGBB         這一點的顏色，每一色差 2 以內
  label 圖檔 x y RRGGBB | 字    從 (x, y) 起一格 8×16，這個顏色的點拼出來的字
  same  圖檔 圖檔 x y 寬 高     兩張圖的這一塊一模一樣；differ 是至少有一點不一樣（有東西在動）

字型從紀錄裡拿：GFX.ELF font 印的「font 」開頭那 95 行。文字模式的畫面是顯示卡自己用字型畫的，
認得出來就表示那份字型是對的。只用標準函式庫。
"""
import re
import sys


def ppm(path, cache={}):
    if path not in cache:
        data = open(path, "rb").read()
        m = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", data)
        cache[path] = (int(m[1]), int(m[2]), data[m.end():])
    return cache[path]


def dot(path, x, y):
    w, h, d = ppm(path)
    return tuple(d[(y * w + x) * 3:(y * w + x) * 3 + 3]) if x < w and y < h else None


def terminal(log):
    """80×25 的終端機印完 log 之後的樣子，與游標在哪（kernel/vga.c 的規則）"""
    rows, x, y = [[" "] * 80 for _ in range(25)], 0, 0
    for c in log:
        if c == "\n": x, y = 0, y + 1
        elif c == "\r": x = 0
        elif c == "\b": x = max(x - 1, 0)
        elif c == "\t": x = (x + 8) & ~7
        elif c == "\f": rows, x, y = [[" "] * 80 for _ in range(25)], 0, 0
        else:
            rows[y][x] = c
            x += 1
        if x >= 80: x, y = 0, y + 1
        if y >= 25: rows, y = rows[1:] + [[" "] * 80], 24
    return rows, (x, y)


def near(a, b):
    return a is not None and all(abs(p - q) <= 2 for p, q in zip(a, b))


def rgb(s):
    return tuple(bytes.fromhex(s))


def main():
    spec, logname = sys.argv[1:3]
    log = open(logname, "rb").read().decode("latin-1").replace("\r\n", "\n")
    font = {}
    for i, m in enumerate(re.finditer(r"^font ([0-9a-f]{32})$", log, re.M)):
        font.setdefault(chr(32 + i % 95), tuple(bytes.fromhex(m[1])))
    if not font:
        sys.exit("FAIL: 紀錄裡沒有字型（gfx font）")
    shape = {v: k for k, v in reversed(font.items())}
    at, bad, n = 0, [], 0

    def read_cell(path, x, y, ink):
        """(x, y) 起 8×16 的那一格，ink(顏色) 說是筆畫的點拼出來的字"""
        return tuple(sum(0x80 >> i for i in range(8) if ink(dot(path, x + i, y + j))) for j in range(16))

    for line in open(spec, encoding="utf-8"):
        line = line.rstrip("\n")
        if not line.strip() or line.startswith("#"):
            continue
        n += 1
        head, _, tail = line.partition(" | ")
        what, path, *args = head.split()
        if what == "size":
            if ppm(path)[:2] != (int(args[0]), int(args[1])):
                bad.append(f"{line}：是 {ppm(path)[:2]}")
        elif what == "pixel":
            got = dot(path, int(args[0]), int(args[1]))
            if not near(got, rgb(args[2])):
                bad.append(f"{line}：是 {bytes(got).hex() if got else '畫面外'}")
        elif what in ("same", "differ"):
            x, y, w, h = map(int, args[1:])
            n_diff = sum(dot(path, x + i, y + j) != dot(args[0], x + i, y + j) for j in range(h) for i in range(w))
            if (n_diff == 0) != (what == "same"):
                bad.append(f"{line}：{n_diff} 個點不一樣")
        elif what == "label":
            x, y, color = int(args[0]), int(args[1]), rgb(args[2])
            got = "".join(shape.get(read_cell(path, x + 8 * i, y, lambda p: near(p, color)), "?") for i in range(len(tail)))
            if got != tail:
                bad.append(f"{line}：看到的是 {got!r}")
        elif what == "text":
            tail = tail.replace("\\n", "\n")
            if tail:
                k = log.find(tail, at)
                if k < 0:
                    bad.append(f"{line}：紀錄裡沒有這段文字")
                    continue
                at = k + len(tail)
            want, cursor = terminal(log[:at] if tail else log)
            if ppm(path)[:2] != (720, 400):
                bad.append(f"{line}：不是文字模式的畫面，大小是 {ppm(path)[:2]}")
                continue
            wrong = []
            for y in range(25):
                row = ""
                for x in range(80):
                    cell = read_cell(path, x * 9, y * 16, lambda p: max(p) > 40)     # 一格 9 點寬，第 9 點是空的
                    if (x, y) == cursor:                                            # 游標一閃一閃的：最下面兩列不看
                        cell = cell[:14] + font.get(want[y][x], (0,) * 16)[14:]
                    row += shape.get(cell, "?")
                if row != "".join(want[y]):
                    wrong.append(f"  第 {y} 列 看到 {row.rstrip()!r}\n         應該 {''.join(want[y]).rstrip()!r}")
            if wrong:
                bad.append(f"{line}：{len(wrong)} 列不一樣\n" + "\n".join(wrong[:4]))
        else:
            bad.append(f"看不懂：{line}")
    for b in bad:
        print("FAIL:", b)
    if bad:
        sys.exit(1)
    print(f"PASS: 畫面上 {n} 項都對（{spec}）")


main()
