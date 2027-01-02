#!/usr/bin/env python3
"""寫作用：產生 Step 55 章裡的機制圖，寫進 docs/_build/src/step55.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step55.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step55.py f-wires    # 只印一張

這一章的顏色：藍綠（asm）= 程式，紫（c）= 桌面，綠（dev）= 共用的頁框，橘（bios）= 出錯的。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step55.body.html"


def f_wires():
    f = Fig("f-wires", 340, "桌面與時鐘之間有三條線：事件的 pipe、要求的 pipe，和一塊共用記憶體。時鐘先畫在自己的記憶體，抄到共用的，說一聲，桌面再抄進自己的")
    f.text(20, 26, "CLOCK.ELF", "s-head")
    f.labeled(20, 42, 190, 50, "自己畫的地方", sub="畫到一半也沒關係", role="asm")
    f.labeled(20, 152, 190, 44, "fd 5：像素", role="asm")
    f.labeled(20, 212, 190, 44, "fd 4：要求", sub="「這一塊畫好了」", role="asm")
    f.labeled(20, 272, 190, 44, "fd 3：事件", sub="按鍵、滑鼠", role="asm")
    f.text(330, 26, "中間", "s-head")
    f.labeled(330, 152, 220, 44, "共用的頁框", sub="200 × 160 × 4 bytes", role="dev")
    f.labeled(330, 212, 220, 44, "pipe", sub="一次 32 bytes", role="c")
    f.labeled(330, 272, 220, 44, "pipe", sub="一件 8 bytes", role="c")
    f.text(670, 26, "DESK.ELF", "s-head")
    f.labeled(670, 42, 210, 50, "視窗的內容", sub="疊的時候只看這一份", role="c")
    f.labeled(670, 152, 210, 44, "看得到同一塊", role="c")
    f.labeled(670, 212, 210, 44, "讀：哪裡變了", role="c")
    f.labeled(670, 272, 210, 44, "寫：發生了什麼事", role="c")
    f.line(115, 94, 115, 148)
    f.text(125, 126, "1 抄過去", "s-sm")
    f.line(212, 174, 326, 174)
    f.line(552, 174, 666, 174)
    f.line(212, 234, 326, 234)
    f.line(552, 234, 666, 234)
    f.line(666, 294, 556, 294)
    f.line(326, 294, 216, 294)
    f.text(236, 226, "2 說一聲", "s-sm")
    f.line(775, 150, 775, 98)
    f.text(785, 126, "3 抄進來", "s-sm")
    return figure(f, "大的資料放共用記憶體，pipe 上只走「哪裡變了」。")


def f_lost():
    f = Fig("f-lost", 300, "上面：桌面看完清單，都沒有東西。這時候另一顆 CPU 寫了 pipe，叫醒落空，桌面才睡下去。下面：睡之前再看一次號碼，不一樣就不睡")
    f.text(20, 26, "漏掉", "s-head")
    f.labeled(20, 42, 180, 44, "看清單：都是空的", role="c")
    f.labeled(330, 42, 180, 44, "寫 pipe、叫醒大家", sub="queue 上沒有人", role="asm")
    f.labeled(640, 42, 240, 44, "睡下去", sub="東西已經到了，沒有人再叫", role="bios")
    f.line(202, 64, 326, 64)
    f.line(512, 64, 636, 64)
    f.text(20, 156, "多一個號碼", "s-head")
    f.labeled(20, 172, 180, 52, "記下號碼 7", sub="看清單：都是空的", role="c")
    f.labeled(330, 172, 180, 52, "寫 pipe，號碼變 8", sub="叫醒大家", role="asm")
    f.labeled(640, 172, 240, 52, "要睡的時候看到 8", sub="和記下的不一樣：回去重看", role="c")
    f.line(202, 198, 326, 198)
    f.line(512, 198, 636, 198)
    f.text(20, 270, "「再看一次號碼」和「排進 queue」拿著同一把鎖，所以這兩步之間插不進人。", "s-sm")
    return figure(f, "看完清單到睡著之間有一條縫，兩顆 CPU 才撞得到。")


def f_refs():
    f = Fig("f-refs", 290, "共用記憶體的物件記著頁框，有四個人拿著它：桌面的映射、時鐘的 fd 5、時鐘的映射。全部放掉才還頁框")
    f.labeled(20, 40, 240, 44, "桌面：mmap 的那一段", role="c")
    f.labeled(20, 100, 240, 44, "桌面：fd（映射之後就關了）", role="c", dashed=True)
    f.labeled(20, 160, 240, 44, "時鐘：fd 5", role="asm")
    f.labeled(20, 220, 240, 44, "時鐘：mmap 的那一段", role="asm")
    f.labeled(400, 110, 200, 66, "shm 物件", sub="refs = 3", role="dev")
    f.labeled(700, 110, 180, 66, "33 個頁框", sub="建的時候就配好", role="dev")
    for y in (62, 182, 242):
        f.line(262, y, 396, 143)
    f.line(262, 122, 396, 143, dashed=True)
    f.line(602, 143, 696, 143)
    f.text(400, 220, "exec 換掉了位址空間，fd 還在，所以物件也還在", "s-sm")
    return figure(f, "頁框跟著物件走，不跟著哪一個行程走。")


ALL = {"f-wires": f_wires, "f-lost": f_lost, "f-refs": f_refs}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
