#!/usr/bin/env python3
"""寫作用：產生 Step 53 章裡的機制圖，寫進 docs/_build/src/step53.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step53.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step53.py f-path     # 只印一張

這一章的顏色：綠（dev）= 裝置，紫（c）= kernel，藍綠（asm）= 程式，橘（bios）= 出錯的。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step53.body.html"


def f_path():
    f = Fig("f-path", 330, "鍵盤與滑鼠接在同一顆 8042，都從 port 0x60 讀。keyboard_irq 看 bit 5 分給 mouse_byte 或 keyboard_byte。文字模式時按鍵進主控台，圖形模式時兩種都進事件的佇列，程式用 read 拿")
    f.labeled(20, 50, 120, 44, "鍵盤", sub="IRQ 1", role="dev")
    f.labeled(20, 150, 120, 44, "滑鼠", sub="IRQ 12", role="dev")
    f.labeled(200, 90, 130, 64, "8042", sub="port 0x60 只有一個", role="dev")
    f.labeled(390, 90, 130, 64, "keyboard_irq", sub="看狀態的 bit 5", role="c")
    f.labeled(580, 30, 140, 44, "keyboard_byte", role="c")
    f.labeled(580, 170, 140, 44, "mouse_byte", sub="湊滿三個", role="c")
    f.labeled(770, 30, 110, 44, "主控台", sub="文字模式", role="c", dashed=True)
    f.labeled(770, 130, 110, 64, "事件佇列", sub="圖形模式", role="c")
    f.labeled(770, 250, 110, 44, "PAINT.ELF", sub="read(fd)", role="asm")
    f.line(142, 72, 196, 112)
    f.line(142, 172, 196, 132)
    f.line(332, 122, 386, 122)
    f.line(522, 108, 576, 56)
    f.line(522, 136, 576, 190)
    f.line(722, 52, 766, 52, dashed=True)
    f.line(700, 76, 770, 128)
    f.line(722, 188, 766, 172)
    f.line(825, 196, 825, 246)
    f.text(20, 316, "兩個裝置、兩條中斷線，讀的卻是同一個 port。所以先讀出來，再看是誰的。", "s-sm")
    return figure(f, "先到的先出來：IRQ 1 進來的時候，排在最前面的可能是滑鼠的 byte。")


def f_three():
    f = Fig("f-three", 300, "上面一列：九個 byte，每三個一組，組成三次移動。下面一列：少了第一個，之後每一組都切在錯的地方")
    f.text(20, 26, "三個一組", "s-head")
    seq = ["開頭", "x", "y"] * 3
    for i, s in enumerate(seq):
        f.labeled(150 + i * 80, 42, 72, 40, s, role="c" if s == "開頭" else None)
    for g in range(3):
        f.line(152 + g * 240, 94, 382 + g * 240 - 2, 94, arrow=False)
        f.text(266 + g * 240, 112, f"第 {g + 1} 次移動", "s-sm", anchor="middle")
    f.text(20, 166, "少了一個", "s-head")
    lost = ["不見了"] + seq[1:]
    for i, s in enumerate(lost):
        f.labeled(150 + i * 80, 182, 72, 40, s, role="bios" if i == 0 else ("c" if s == "開頭" else None), dashed=i == 0)
    for g in range(2):
        f.line(232 + g * 240, 234, 462 + g * 240 - 2, 234, arrow=False)
        f.text(346 + g * 240, 252, "x 被當成開頭", "s-sm", anchor="middle")
    f.text(20, 286, "開頭那一個的 bit 3 一定是 1。看到不是 1 的，就知道切錯了，丟掉它再看下一個。", "s-sm")
    return figure(f, "只數「第幾個」的話，少一個就永遠錯下去。")


def f_queue():
    f = Fig("f-queue", 300, "佇列裡有按下 A、移動、按下 B。再來一次移動併進最後一個移動；剩下的空格裡有兩格留給 A 與 B 的放開")
    f.text(20, 26, "還沒有人讀", "s-head")
    xs = [20, 130, 240, 350]
    for x, s, sub in zip(xs, ["按下 A", "按下 B", "移動", ""], ["", "", "(3, −2)", ""]):
        if s:
            f.labeled(x, 42, 102, 50, s, sub=sub or None, role="c")
    f.labeled(350, 42, 102, 50, "空的", dashed=True)
    f.labeled(460, 42, 102, 50, "空的", dashed=True)
    f.labeled(620, 42, 120, 50, "留給放開 A", role="bios", dashed=True)
    f.labeled(750, 42, 120, 50, "留給放開 B", role="bios", dashed=True)
    f.text(20, 150, "又來了", "s-head")
    f.labeled(130, 166, 150, 44, "移動 (1, 5)", role="dev")
    f.labeled(330, 166, 150, 44, "按下 C", role="dev")
    f.labeled(620, 166, 150, 44, "放開 A", role="dev")
    f.line(215, 164, 280, 96)
    f.line(405, 164, 405, 96)
    f.line(690, 164, 680, 96)
    f.text(130, 232, "併成 (4, 3)", "s-sm")
    f.text(330, 232, "要兩格：它自己與它的放開", "s-sm")
    f.text(620, 232, "一定有位置", "s-sm")
    f.text(20, 280, "每收下一個「按下」，就替它的「放開」留一格。沒有兩格可用，就連「按下」也不收。", "s-sm")
    return figure(f, "三種事件不一樣重要，滿的時候做法也不一樣。")


ALL = {"f-path": f_path, "f-three": f_three, "f-queue": f_queue}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
