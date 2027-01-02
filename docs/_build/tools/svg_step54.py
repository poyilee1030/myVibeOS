#!/usr/bin/env python3
"""寫作用：產生 Step 54 章裡的機制圖，寫進 docs/_build/src/step54.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step54.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step54.py f-stack    # 只印一張

這一章的顏色：藍綠（asm）= 視窗自己的記憶體，紫（c）= 桌面疊的，綠（dev）= 顯示記憶體，橘（bios）= 變過的地方。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step54.body.html"


def f_stack():
    f = Fig("f-stack", 320, "三個視窗各有自己的記憶體。桌面照前後順序，從桌布開始，一個一個疊到 back，最後放游標，再把 back 抄到顯示記憶體")
    f.text(20, 26, "每個視窗自己的", "s-head")
    for i, (n, s) in enumerate((("Red 的內容", "被蓋住一角也不知道"), ("Blue 的內容", ""), ("Green 的內容", "在最前面"))):
        f.labeled(20, 42 + i * 66, 220, 50, n, sub=s or None, role="asm")
    f.text(330, 26, "疊的順序", "s-head")
    steps = ["1 桌布", "2 Red", "3 Blue", "4 Green", "5 游標"]
    for i, s in enumerate(steps):
        f.labeled(330, 42 + i * 40, 150, 32, s, role="c")
    f.text(560, 26, "back（RAM）", "s-head")
    f.labeled(560, 92, 140, 84, "疊好的一張", sub="一塊一塊補", role="c")
    f.text(770, 26, "顯示記憶體", "s-head")
    f.labeled(770, 92, 110, 84, "螢幕", sub="只看到結果", role="dev")
    f.line(242, 67, 326, 98)
    f.line(242, 133, 326, 138)
    f.line(242, 199, 326, 178)
    f.line(482, 134, 556, 134)
    f.line(702, 134, 766, 134)
    f.text(20, 296, "後畫的蓋掉先畫的。中間的過程都在 RAM 裡，螢幕上看不到「先畫後面的、再被蓋掉」。", "s-sm")
    return figure(f, "合成：每個視窗只管自己，誰在誰上面只有桌面知道。")


def f_dirty():
    f = Fig("f-dirty", 300, "左邊：視窗往右移一點，舊的與新的位置幾乎疊在一起，併成一個長方形。右邊：移得很遠，兩塊分開，不併")
    f.text(20, 26, "移一點點：併成一個", "s-head")
    f.labeled(40, 50, 220, 130, "", role="asm", dashed=True)
    f.labeled(80, 50, 220, 130, "", role="asm")
    f.box(32, 42, 276, 146, role="bios", dashed=True)
    f.text(170, 120, "舊的　新的", "s-lbl", anchor="middle")
    f.text(40, 216, "包住兩個的那一塊，比兩塊加起來小", "s-sm")
    f.text(460, 26, "移很遠：留兩個", "s-head")
    f.labeled(480, 50, 130, 80, "舊的", role="asm", dashed=True)
    f.labeled(740, 130, 130, 80, "新的", role="asm")
    f.box(472, 42, 146, 96, role="bios", dashed=True)
    f.box(732, 122, 146, 96, role="bios", dashed=True)
    f.text(480, 246, "包住兩個的話，中間一大片沒變過的也要重畫", "s-sm")
    f.text(20, 282, "虛線的橘框是要重畫的地方。整個畫面有 786432 個像素，移 10 點只要畫 68952 個。", "s-sm")
    return figure(f, "只重畫變過的地方，還要決定分成幾塊。")


def f_half():
    f = Fig("f-half", 250, "一個 x = 2、w = 4 的長方形，包含第 2、3、4、5 個像素，右邊界是 6，不包含。隔壁的長方形從 6 開始，剛好接上")
    f.text(20, 26, "第幾個像素", "s-head")
    for i in range(10):
        role = "asm" if 2 <= i < 6 else ("c" if i >= 6 else None)
        f.labeled(60 + i * 80, 44, 76, 46, str(i), role=role)
    f.text(220 + 156, 122, "x = 2，w = 4：到 x + w = 6，不含 6", "s-lbl", anchor="middle")
    f.text(540 + 156, 122, "隔壁從 6 開始", "s-lbl", anchor="middle")
    f.text(60, 176, "寬 = 右邊界 − 左邊界，不用加一減一", "s-sm")
    f.text(60, 200, "兩個相鄰的長方形共用一個邊界，不會疊到，也不會有縫", "s-sm")
    f.text(60, 224, "右邊界 ≤ 左邊界，就是空的", "s-sm")
    return figure(f, "右邊與下面的邊界不算在內：全部的函式都要這樣想。")


ALL = {"f-stack": f_stack, "f-dirty": f_dirty, "f-half": f_half}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
