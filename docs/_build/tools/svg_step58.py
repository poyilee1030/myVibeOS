#!/usr/bin/env python3
"""寫作用：產生 Step 58 章裡的機制圖，寫進 docs/_build/src/step58.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step58.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step58.py f-pipe     # 只印一張

這一章的顏色：藍綠（asm）= 機器碼，紫（c）= 編譯器的函式，綠（dev）= 原始碼與詞，橘（bios）= 還沒填好的洞。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step58.body.html"


def f_pipe():
    f = Fig("f-pipe", 300, "原始碼 return a 減 b 乘 2 分號，next 切成七個詞，statement、binary、unary 照文法讀，code 吐出 byte 接在 text 的後面")
    f.text(20, 26, "原始碼", "s-head")
    f.labeled(20, 40, 300, 32, "return a - b * 2;", role="dev", title_cls="s-mono")
    f.text(20, 108, "① next()：切成詞", "s-head")
    x = 20
    for s, w in (("return", 70), ("a", 34), ("-", 34), ("b", 34), ("*", 34), ("2", 34), (";", 34)):
        f.labeled(x, 120, w, 32, s, role="dev", title_cls="s-mono")
        x += w + 8
    f.text(20, 190, "② 一層叫一層的函式：照文法看懂", "s-head")
    x = 20
    for s, sub in (("statement()", "看到 return"), ("binary(1)", "a 減掉一個東西"), ("binary(6)", "b 乘以 2")):
        f.labeled(x, 204, 150, 48, s, sub=sub, role="c")
        if x > 20:
            f.line(x - 28, 228, x - 4, 228)
        x += 180
    f.text(590, 108, "③ code()：吐機器碼", "s-head")
    for i, (b, s) in enumerate((("8b 00", "拿 a 的內容"), ("50", "推進堆疊"), ("0f af c1", "乘"), ("29 c8", "減"), ("c9 c3", "回去"))):
        f.labeled(590, 120 + i * 30, 110, 26, b, role="asm", title_cls="s-mono")
        f.text(712, 138 + i * 30, s, "s-sm")
    f.line(534, 228, 584, 200)
    f.text(20, 284, "三件事同時進行：要下一個詞的時候才切，看懂一點就馬上吐。讀完一次，程式也寫完了。", "s-sm")
    return figure(f, "從字到 byte，中間沒有存下任何東西。")


def f_stack():
    f = Fig("f-stack", 290, "a 是 50、b 是 4，算 a 減 b 乘 2：50 推進堆疊，4 推進堆疊，2 放 ecx，拿回 4 乘起來得 8，8 放 ecx，拿回 50 減掉得 42")
    steps = (("push a", "50", ["50"]), ("push b", "4", ["50", "4"]), ("eax = 2", "2", ["50", "4"]),
             ("pop、乘", "4 * 2 = 8", ["50"]), ("pop、減", "50 - 8 = 42", []))
    for i, (what, eax, stack) in enumerate(steps):
        x = 20 + i * 176
        f.text(x, 26, what, "s-head")
        f.labeled(x, 40, 150, 34, eax, role="asm", title_cls="s-mono")
        for k in range(2):
            have = k < len(stack)
            f.labeled(x + 30, 180 - k * 42, 90, 36, stack[k] if have else "", role="c" if have else None, title_cls="s-mono", dashed=not have, faint=not have)
        f.text(x + 30, 236, "堆疊", "s-sm")
        if i:
            f.line(x - 22, 57, x - 4, 57)
    f.text(20, 92, "上面一格是 eax", "s-sm")
    f.text(20, 272, "每一個運算結束的時候，堆疊都回到它開始之前的樣子。所以裡面再包多少層，外面都不用知道。", "s-sm")
    return figure(f, "算 50 - 4 * 2：先算好的放著，輪到它再拿。")


def f_hole():
    f = Fig("f-hole", 290, "吐出 je 的時候後面四個 byte 先放 0，記住位置；吐完 a = 1 之後，知道了目的地，回去填 0f")
    f.text(20, 26, "看完 if (a)", "s-head")
    f.labeled(20, 40, 90, 34, "0f 84", role="asm", title_cls="s-mono")
    f.labeled(114, 40, 130, 34, "00 00 00 00", role="bios", title_cls="s-mono")
    f.text(262, 62, "je，往前跳：可是 a = 1; 還沒有讀到，不知道它有多長", "s-sm")
    f.text(20, 112, "吐完 a = 1;", "s-head")
    f.labeled(20, 126, 90, 34, "0f 84", role="asm", title_cls="s-mono")
    f.labeled(114, 126, 130, 34, "0f 00 00 00", role="dev", title_cls="s-mono")
    f.labeled(248, 126, 330, 34, "a = 1; 的機器碼，15 bytes", role="asm")
    f.labeled(582, 126, 180, 34, "後面的程式", role="asm", dashed=True, faint=True)
    f.path("M 584 166 C 560 226, 200 226, 180 166")
    f.text(262, 236, "patch()：從洞的後面到這裡是 15，回去填", "s-sm")
    f.text(20, 274, "CPU 算距離，是從這個指令「後面」開始算的，不是從指令的開頭。", "s-sm")
    return figure(f, "先空四個 byte，知道了再回來填。")


def f_frame():
    f = Fig("f-frame", 300, "呼叫 f(50, 4)：堆疊由高到低是 50、4、返回位址、舊的 ebp、區域變數。最後一個參數在 ebp 加 8，前一個在 ebp 加 12")
    rows = (("50", "a：第一個推的", "ebp + 12", "c"), ("4", "b：最後推的", "ebp + 8", "c"), ("返回位址", "call 推的", "ebp + 4", "asm"),
            ("舊的 ebp", "f 一進來推的", "ebp", "asm"), ("區域變數", "第一個 int", "ebp - 4", "dev"))
    f.text(20, 26, "高的位址", "s-sm")
    for i, (a, b, c, role) in enumerate(rows):
        y = 40 + i * 44
        f.labeled(150, y, 190, 38, a, role=role)
        f.text(20, y + 24, c, "s-mono")
        f.text(360, y + 24, b, "s-sm")
    f.text(540, 64, "參數的位置要等全部看完才知道：", "s-sm")
    f.text(540, 88, "第 i 個（從 0 數）在 ebp + 8 + 4 × (n - 1 - i)", "s-mono")
    f.text(540, 152, "call 回來之後", "s-head")
    f.text(540, 176, "add $8, %esp：推了幾個，就收回幾個", "s-sm")
    f.text(540, 208, "忘了這一步，外面那一層的 pop", "s-sm")
    f.text(540, 228, "拿到的會是參數，不是自己推的東西", "s-sm")
    f.text(20, 284, "低的位址", "s-sm")
    return figure(f, "f(50, 4) 執行時的堆疊。")


ALL = {"f-pipe": f_pipe, "f-stack": f_stack, "f-hole": f_hole, "f-frame": f_frame}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
