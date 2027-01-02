#!/usr/bin/env python3
"""寫作用：產生 Step 56 章裡的機制圖，寫進 docs/_build/src/step56.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step56.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step56.py f-path     # 只印一張

這一章的顏色：藍綠（asm）= 程式，紫（c）= kernel，綠（dev）= 桌面與畫面，橘（bios）= 卡住的。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step56.body.html"


def f_path():
    f = Fig("f-path", 300, "按一個鍵：桌面把事件給終端機，終端機換成字寫進 pty，shell 讀到。shell 印的字走另一條環回到終端機，終端機畫成像素，桌面疊到螢幕")
    f.labeled(20, 60, 150, 190, "DESK.ELF", sub="焦點、疊圖", role="dev")
    f.labeled(290, 60, 170, 190, "TERM.ELF", sub="鍵變字、字變畫面", role="asm")
    f.labeled(590, 40, 130, 60, "打的字", sub="256 bytes", role="c")
    f.labeled(590, 125, 130, 60, "tty", sub="前景是哪一組", role="c")
    f.labeled(590, 210, 130, 60, "要印的字", sub="2048 bytes", role="c")
    f.labeled(800, 60, 90, 190, "shell", sub="fd 0、1、2", role="asm")
    f.text(620, 26, "pty", "s-head")
    f.line(172, 90, 286, 90)
    f.text(190, 80, "按鍵事件", "s-sm")
    f.line(286, 220, 176, 220)
    f.text(196, 240, "像素", "s-sm")
    f.line(462, 80, 586, 72)
    f.line(722, 72, 796, 80)
    f.line(796, 230, 726, 238)
    f.line(586, 238, 466, 230)
    f.line(462, 140, 586, 152)
    f.text(480, 138, "Ctrl＋C", "s-sm")
    f.text(20, 288, "shell 那一頭看起來和鍵盤、螢幕一樣，所以 shell 一行都不用改。", "s-sm")
    return figure(f, "pty 是兩條環，加上一個記得前景的 tty。")


def f_fg():
    f = Fig("f-fg", 280, "左邊：整台機器只有一個前景，兩個終端機搶。右邊：每個 tty 各記一個，在哪裡按的就送給哪一個")
    f.text(20, 26, "一個變數", "s-head")
    f.labeled(20, 46, 150, 46, "終端機 A", sub="loop", role="asm")
    f.labeled(20, 110, 150, 46, "終端機 B", sub="ping", role="asm")
    f.labeled(20, 174, 150, 46, "文字主控台", sub="desk", role="dev")
    f.labeled(270, 110, 140, 46, "前景", sub="只記得最後一個", role="bios")
    for y in (69, 133, 197):
        f.line(172, y, 266, 133)
    f.text(480, 26, "每個 tty 一個", "s-head")
    f.labeled(480, 46, 150, 46, "終端機 A", sub="loop", role="asm")
    f.labeled(480, 110, 150, 46, "終端機 B", sub="ping", role="asm")
    f.labeled(480, 174, 150, 46, "文字主控台", sub="desk", role="dev")
    for y, n in ((46, "pty A 的前景"), (110, "pty B 的前景"), (174, "主控台的前景")):
        f.labeled(730, y, 150, 46, n, role="c")
        f.line(632, y + 23, 726, y + 23)
    f.text(20, 262, "Ctrl＋C 從哪一個終端機寫進來，就看那一個的。", "s-sm")
    return figure(f, "前景屬於終端機，不屬於整台機器。")


def f_dead():
    f = Fig("f-dead", 260, "如果終端機寫字也會睡：字滿了，終端機等 shell 來讀；shell 印的字也滿了，shell 等終端機來讀。兩邊互相等")
    f.labeled(40, 90, 200, 70, "終端機", sub="睡在「寫打的字」", role="bios")
    f.labeled(660, 90, 200, 70, "shell", sub="睡在「寫要印的字」", role="bios")
    f.labeled(350, 40, 200, 50, "打的字：滿了", sub="等 shell 來讀", role="c")
    f.labeled(350, 160, 200, 50, "要印的字：滿了", sub="等終端機來讀", role="c")
    f.line(242, 110, 346, 72)
    f.line(552, 68, 656, 106)
    f.line(658, 146, 554, 180)
    f.line(346, 180, 244, 146)
    f.text(40, 242, "解法：終端機寫字從來不睡，放不下就少收。真的鍵盤也是這樣。", "s-sm")
    return figure(f, "兩條環、兩個人，都會睡的話就可能互相等。")


ALL = {"f-path": f_path, "f-fg": f_fg, "f-dead": f_dead}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
