#!/usr/bin/env python3
"""寫作用：產生 Step 51 章裡的機制圖，寫進 docs/_build/src/step51.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step51.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step51.py f-lost     # 只印一張

這一章的顏色：藍綠（asm）= 第一條執行緒，綠（dev）= 第二條執行緒，紫（c）= 在 kernel 裡，橘（bios）= 出錯。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step51.body.html"


def f_paths():
    f = Fig("f-paths", 290, "上面一排：沒有人搶，一條原子指令拿到，做事，一條原子指令放掉，全程在 ring 3。下面一排：搶不到，進 kernel 睡，被叫醒再拿一次")
    f.text(20, 26, "沒有人搶", "s-head")
    f.labeled(20, 42, 200, 44, "0 → 1", sub="一條指令", role="asm")
    f.labeled(228, 42, 300, 44, "做事", role="asm")
    f.labeled(536, 42, 200, 44, "1 → 0", sub="一條指令", role="asm")
    f.text(760, 69, "不進 kernel", "s-key")
    f.text(20, 126, "搶不到", "s-head")
    f.labeled(20, 142, 130, 44, "→ 2", sub="我要等", role="dev")
    f.labeled(158, 142, 260, 44, "futex_wait：還是 2 就睡", role="c")
    f.labeled(426, 142, 160, 44, "被叫醒", role="c")
    f.labeled(594, 142, 130, 44, "0 → 2", role="dev")
    f.labeled(732, 142, 148, 44, "做事", role="dev")
    f.labeled(280, 226, 280, 40, "拿著的人：2 → 0，futex_wake", role="asm")
    f.line(480, 224, 480, 190)
    return figure(f, "大部分的時候走上面那一排。kernel 只在真的有人要睡的時候出場。")


def f_lost():
    f = Fig("f-lost", 360, "上半：決定要睡之後，放鎖的人先放掉、來叫，沒有人在睡；接著才睡下去，永遠不醒。下半：kernel 再看一次值，發現變成 0，不睡")
    f.text(20, 26, "不再看一次", "s-head")
    f.labeled(20, 42, 180, 40, "看到 2，決定去睡", role="dev")
    f.labeled(430, 42, 210, 40, "睡下去", role="bios")
    f.labeled(648, 42, 232, 40, "沒有人會來叫了", role="bios")
    f.labeled(210, 102, 210, 40, "放掉，叫人：沒有人在睡", role="asm")
    f.line(202, 62, 428, 62, dashed=True)
    f.text(20, 190, "kernel 再看一次", "s-head")
    f.labeled(20, 206, 180, 40, "看到 2，決定去睡", role="dev")
    f.labeled(430, 206, 210, 40, "拿鎖、看值：是 0", role="c")
    f.labeled(648, 206, 232, 40, "不睡，回去再搶", role="dev")
    f.labeled(210, 266, 210, 40, "放掉，叫人：沒有人在睡", role="asm")
    f.line(202, 226, 428, 226, dashed=True)
    f.text(20, 340, "虛線是進 kernel 的那一段路。別條可以在中間做任何事，所以進去之前看到的不算數。", "s-sm")
    return figure(f, "把看到的值一起交給 kernel，它在鎖裡面比一次，空隙就不見了。")


def f_split():
    f = Fig("f-split", 300, "前後各半：第一條早就做完在等，第二條還在做。切成小段輪流拿：兩條幾乎同時做完")
    f.text(20, 26, "前後各半", "s-head")
    f.labeled(20, 42, 290, 40, "0 到 100 萬", role="asm")
    f.labeled(318, 42, 222, 40, "等", role="bios", dashed=True)
    f.labeled(20, 90, 520, 40, "100 萬到 200 萬", role="dev")
    f.text(20, 176, "切成小段，誰有空誰拿", "s-head")
    w = (40, 44, 50, 54, 58, 62, 66)
    for row, role, y, off in ((0, "asm", 192, 0), (1, "dev", 240, 1)):
        x = 20
        for i in range(7):
            ww = w[i] + (3 if row else 0)
            f.box(x, y, ww, 40, role)
            x += ww + 5
    f.text(450, 218, "兩條差不多同時做完", "s-sm")
    f.text(450, 266, "最多差一小段", "s-sm")
    return figure(f, "整件事做完的時間，是最慢的那一條做完的時間。")


ALL = {"f-paths": f_paths, "f-lost": f_lost, "f-split": f_split}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
