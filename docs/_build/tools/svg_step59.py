#!/usr/bin/env python3
"""寫作用：產生 Step 59 章裡的機制圖，寫進 docs/_build/src/step59.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step59.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step59.py f-step     # 只印一張

這一章的顏色：藍綠（asm）= 機器碼與編好的程式，紫（c）= 編譯器，綠（dev）= 原始碼與記憶體裡的資料，橘（bios）= 走錯的。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step59.body.html"


def f_files():
    f = Fig("f-files", 230, "lib.c 與 sum.c 依序進到同一個編譯器，名字都記在同一張表，行號各算各的，出來一個 sum.elf")
    f.labeled(20, 30, 150, 56, "lib.c", sub="puts、putd、read…", role="dev")
    f.labeled(20, 120, 150, 56, "sum.c", sub="main", role="dev")
    f.labeled(290, 60, 250, 90, "cc", sub="一張名字的表，從頭用到尾", role="c")
    f.labeled(660, 77, 180, 56, "sum.elf", sub="兩個檔案的程式都在裡面", role="asm")
    f.line(172, 58, 286, 88)
    f.line(172, 148, 286, 122)
    f.text(196, 62, "先讀", "s-sm")
    f.text(196, 152, "再讀", "s-sm")
    f.line(542, 105, 656, 105)
    f.text(20, 212, "換檔案的時候，只有檔名與行號重新開始。所以錯誤訊息說的是 sum.c 的第 3 行，不是接在一起之後的第 110 行。", "s-sm")
    return figure(f, "函式庫就是排在前面的另一個原始檔。")


def f_step():
    f = Fig("f-step", 280, "同樣是加 1：int 指標從 0x40200000 走到 0x40200004，char 指標走到 0x40200001")
    f.text(20, 26, "int *p，p + 1", "s-head")
    for i in range(3):
        f.labeled(150 + i * 200, 40, 196, 40, f"a[{i}]", role="dev", title_cls="s-mono")
        f.text(150 + i * 200, 98, f"...{i * 4:02x}", "s-sm")
    f.path("M 160 112 C 200 138, 310 138, 346 112")
    f.text(210, 148, "走 4 個 byte", "s-sm")
    f.text(20, 186, "char *q，q + 1", "s-head")
    for i in range(12):
        f.labeled(150 + i * 50, 200, 46, 40, f"s[{i}]" if i < 4 else "", role="dev", title_cls="s-mono")
    f.path("M 160 252 C 170 272, 200 272, 212 252")
    f.text(224, 268, "走 1 個 byte", "s-sm")
    return figure(f, "「加 1」是走到下一個，不是下一個 byte。")


def f_for():
    f = Fig("f-for", 300, "for 的四塊在檔案裡的順序是條件、改變、身體；執行的順序是條件、身體、改變，靠三個 jmp 接起來")
    f.text(20, 26, "原始碼的順序，也是機器碼的順序", "s-head")
    for x, w, s, sub, role in ((20, 130, "n = 0", "做一次", "dev"), (190, 170, "n < 9", "不成立就跳到外面", "c"), (400, 150, "n++", "做完跳回條件", "asm"), (590, 150, "n = 5;", "做完跳到 n++", "asm"), (780, 100, "後面", "", None)):
        f.labeled(x, 60, w, 56, s, sub=sub or None, role=role)
    f.line(152, 88, 186, 88)
    f.path("M 300 118 C 340 190, 620 190, 660 120")
    f.text(420, 166, "成立：跳過 n++", "s-sm")
    f.path("M 650 56 C 620 20, 510 20, 480 56")
    f.path("M 470 120 C 440 150, 300 150, 250 120")
    f.path("M 210 120 C 260 250, 800 250, 830 120", dashed=True)
    f.text(480, 236, "不成立：出去", "s-sm")
    f.text(20, 286, "continue 要跳到 n++，不是跳回條件；break 跳到最後面。", "s-sm")
    return figure(f, "第三格寫在前面，卻最後才做。")


def f_map():
    f = Fig("f-map", 300, "編好的程式在位址空間裡的位置：0x40000000 程式、0x40100000 字串、0x40180000 有初始值的全域變數、0x40200000 沒有初始值的，後面是 heap，最上面是堆疊")
    rows = (("0x40000000", "程式", "讀、執行", "asm", "在檔案裡"), ("0x40100000", "字串常數", "只能讀", "c", "在檔案裡"), ("0x40180000", "有初始值的全域變數", "讀、寫", "dev", "在檔案裡"),
            ("0x40200000", "沒有初始值的", "讀、寫", "dev", "檔案裡只有一個數字：多大"), ("接在後面", "heap", "sbrk 往上長", None, "執行的時候才有"), ("到 0x40400000", "堆疊", "往下長，64 KB", None, "執行的時候才有"))
    for i, (at, what, can, role, where) in enumerate(rows):
        y = 20 + i * 42
        f.text(20, y + 23, at, "s-mono")
        f.labeled(150, y, 260, 36, what, role=role, dashed=role is None)
        f.text(430, y + 23, can, "s-sm")
        f.text(580, y + 23, where, "s-sm")
    f.text(20, 290, "權限不一樣的，一定要在不同的頁。位址先講好，吐程式的時候就不用留洞。", "s-sm")
    return figure(f, "同樣叫「變數」，放在四個不同的地方。")


ALL = {"f-files": f_files, "f-step": f_step, "f-for": f_for, "f-map": f_map}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
