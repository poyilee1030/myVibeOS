#!/usr/bin/env python3
"""寫作用：產生 Step 50 章裡的機制圖，寫進 docs/_build/src/step50.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step50.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step50.py f-fill     # 只印一張

這一章的顏色：藍綠（asm）= 第一條執行緒，綠（dev）= 第二條執行緒，紫（c）= 拿著鎖、或 kernel 保證沒有別人，橘（bios）= 出錯。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step50.body.html"


def f_assume():
    f = Fig("f-assume", 250, "三個時期：Step 43 一個行程一條，自己的東西只有自己用；Step 49 有好幾條但不准同時跑；Step 50 同時跑，要自己的鎖")
    cols = (("第 43 章", "一個行程只有一條", "「只有自己在用」自動成立", "不用鎖", None),
            ("第 49 章", "好幾條，不准同時跑", "排程替它保證", "不用鎖", None),
            ("這一章", "好幾條，同時跑", "不成立了", "vm->lock、files_lock、task_stop", "c"))
    for i, (a, b, c, d, role) in enumerate(cols):
        x = 20 + i * 290
        f.text(x, 28, a, "s-head")
        f.labeled(x, 42, 270, 44, b, role="asm" if i < 2 else "dev")
        f.labeled(x, 96, 270, 44, c, role="bios" if i == 2 else None)
        f.labeled(x, 150, 270, 44, d, role=role)
    f.text(20, 224, "中間那一格是「為什麼可以不拿鎖」。它變了，最下面那一格就要跟著變。", "s-sm")
    return figure(f, "省掉的鎖不是不需要，是靠一句話換來的。那句話要寫下來，才知道什麼時候要還。")


def f_fill():
    f = Fig("f-fill", 330, "兩條同時碰同一頁：各自在自己的窗口填好一頁。第一條拿鎖，看到空的，放上去；第二條拿到鎖，看到已經有了，把自己的還回去")
    f.text(20, 26, "時間往右", "s-head")
    f.text(20, 71, "第一條", "s-key")
    f.text(20, 241, "第二條", "s-key")
    f.labeled(90, 46, 150, 40, "拿一個頁框", role="asm")
    f.labeled(248, 46, 170, 40, "在窗口 1 填好", role="asm")
    f.labeled(426, 46, 210, 40, "拿鎖：空的，放上去", role="c")
    f.labeled(90, 216, 150, 40, "拿一個頁框", role="dev")
    f.labeled(248, 216, 170, 40, "在窗口 2 填好", role="dev")
    f.labeled(426, 216, 210, 40, "等鎖", role="dev", dashed=True)
    f.labeled(644, 216, 226, 40, "拿到：已經有了，還回去", role="c")
    f.labeled(426, 130, 444, 44, "page table 的那一格：空的 → 第一條的頁框")
    f.line(530, 88, 530, 126)
    f.line(757, 214, 757, 178)
    f.text(20, 296, "填的時候沒有鎖，兩邊可以同時做。拿著鎖的時間很短：看一眼，寫一個數字。", "s-sm")
    return figure(f, "第一次看是提示，鎖裡面那一次才算。別條從來看不到填到一半的頁。")


def f_stale():
    f = Fig("f-stale", 380, "上半：只清自己的 TLB，第二顆還記得舊的翻譯，寫進已經給了別人的頁框。下半：先叫第二顆停在門外，改表、還頁框，放它進來時先清 TLB")
    f.text(20, 26, "只清自己這一顆", "s-head")
    f.labeled(20, 42, 200, 44, "CPU 0：清掉 PTE", role="asm")
    f.labeled(228, 42, 200, 44, "CPU 0：還頁框", role="asm")
    f.labeled(436, 42, 200, 44, "別的行程拿到它")
    f.labeled(20, 104, 616, 44, "CPU 1：TLB 記得舊的，一直寫", role="dev")
    f.labeled(660, 104, 220, 44, "寫進別人的頁", role="bios")
    f.line(638, 126, 658, 126)
    f.text(20, 196, "先叫它停", "s-head")
    f.labeled(20, 212, 160, 44, "CPU 0：送中斷", role="asm")
    f.labeled(188, 212, 250, 44, "清掉 PTE、還頁框", role="c")
    f.labeled(446, 212, 150, 44, "放掉大鎖", role="asm")
    f.labeled(20, 284, 110, 44, "CPU 1：寫", role="dev")
    f.labeled(138, 284, 458, 44, "停在大鎖外面", role="c", dashed=True)
    f.labeled(604, 284, 120, 44, "清 TLB", role="dev")
    f.labeled(732, 284, 148, 44, "再寫：#PF", role="dev")
    f.line(100, 258, 136, 282)
    f.line(560, 258, 602, 282)
    f.text(20, 360, "紫色的那一段，整個位址空間只有 CPU 0 在用，所以連小鎖都不用拿。", "s-sm")
    return figure(f, "頁框要等每一顆都忘掉舊的翻譯，才能給別人。")


ALL = {"f-assume": f_assume, "f-fill": f_fill, "f-stale": f_stale}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
