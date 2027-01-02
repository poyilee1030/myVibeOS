#!/usr/bin/env python3
"""寫作用：產生 Step 52 章裡的機制圖，寫進 docs/_build/src/step52.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step52.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step52.py f-same     # 只印一張

這一章的顏色：藍綠（asm）= 程式，紫（c）= kernel，綠（dev）= 顯示卡，橘（bios）= 被蓋掉。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step52.body.html"


def f_two():
    f = Fig("f-two", 300, "上半是文字模式：記憶體裡是字的號碼，顯示卡查字型，變成像素。下半是圖形模式：記憶體裡就是像素，直接送到螢幕，字要程式自己查字型畫")
    f.text(20, 26, "文字模式", "s-head")
    f.labeled(20, 42, 230, 50, "0xB8000：字的號碼", sub="80 × 25 格，4000 bytes", role="c")
    f.labeled(330, 42, 230, 50, "顯示卡查字型", sub="'A' → 16 列 8 個點", role="dev")
    f.labeled(640, 42, 240, 50, "螢幕", sub="720 × 400 個點", role="dev")
    f.line(252, 67, 326, 67)
    f.line(562, 67, 636, 67)
    f.text(20, 160, "圖形模式", "s-head")
    f.labeled(20, 176, 230, 50, "程式查字型、填像素", sub="kernel 不畫", role="asm")
    f.labeled(330, 176, 230, 50, "framebuffer：像素", sub="1024 × 768 × 4 bytes", role="dev")
    f.labeled(640, 176, 240, 50, "螢幕", sub="照抄", role="dev")
    f.line(252, 201, 326, 201)
    f.line(562, 201, 636, 201)
    f.text(20, 270, "圖形模式少了中間那一步。換來的是什麼都畫得出來，代價是什麼都要自己畫。", "s-sm")
    return figure(f, "字本來就是畫出來的，只是文字模式時由顯示卡畫。")


def f_same():
    f = Fig("f-same", 330, "顯示記憶體 16 MB。文字模式時開頭放著文字與字型，圖形模式時同一個地方放像素，文字與字型就被蓋掉了。進去之前存到 RAM，出來再寫回去")
    f.text(20, 26, "顯示記憶體的開頭", "s-head")
    f.text(20, 66, "文字模式", "s-lbl")
    f.labeled(130, 42, 170, 40, "文字", role="c")
    f.labeled(308, 42, 170, 40, "字型", role="c")
    f.labeled(486, 42, 394, 40, "沒有用到", role="dev", dashed=True)
    f.text(20, 126, "圖形模式", "s-lbl")
    f.labeled(130, 102, 750, 40, "像素：從第 0 列開始，一列一列", role="asm")
    f.text(20, 196, "RAM", "s-head")
    f.labeled(130, 212, 170, 50, "vga.c 的 cells", sub="一直都有一份", role="c")
    f.labeled(308, 212, 170, 50, "screen.c 的 glyphs", sub="進去之前讀出來", role="c")
    f.labeled(486, 212, 200, 50, "screen.c 的 regs", sub="39 個暫存器", role="c")
    f.line(215, 210, 215, 146, dashed=True)
    f.line(393, 210, 393, 146, dashed=True)
    f.text(20, 304, "換回文字的時候，這三樣都要寫回去。少一樣，螢幕就是亂的。", "s-sm")
    return figure(f, "兩種模式用的是同一塊記憶體，所以後來的蓋掉先來的。")


def f_fd():
    f = Fig("f-fd", 300, "GFX.ELF 的 fd 3 與它的一段 mmap 都指著同一個開檔物件，子行程的也是，人數是 4。人數到 0 時 screen_leave 換回文字")
    f.labeled(20, 30, 230, 44, "GFX.ELF：fd 3", role="asm")
    f.labeled(20, 84, 230, 44, "GFX.ELF：mmap 的那一段", role="asm")
    f.labeled(20, 158, 230, 44, "子行程：fd 3", role="asm", dashed=True)
    f.labeled(20, 212, 230, 44, "子行程：mmap 的那一段", role="asm", dashed=True)
    f.labeled(380, 110, 200, 66, "開檔物件", sub="種類：畫面，refs = 4", role="c")
    f.labeled(680, 110, 200, 66, "screen_leave", sub="refs 到 0 才呼叫", role="dev")
    for y in (52, 106, 180, 234):
        f.line(252, y, 376, 143)
    f.line(582, 143, 676, 143)
    f.text(20, 286, "程式不管怎麼結束，kernel 都會關掉它的 fd、拿掉它的映射。所以一定換得回來。", "s-sm")
    return figure(f, "「誰在用畫面」不用另外記，用的是檔案本來就有的人數。")


ALL = {"f-two": f_two, "f-same": f_same, "f-fd": f_fd}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
