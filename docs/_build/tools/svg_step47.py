#!/usr/bin/env python3
"""寫作用：產生 Step 47 章裡的機制圖，寫進 docs/_build/src/step47.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step47.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step47.py f-url      # 只印一張

這一章的顏色：紫（c）= 我們這一邊，綠（dev）= 對方與線上，藍綠（asm）= 邊界、長度，橘（bios）= 出錯；沒有顏色 = ring 3 的程式。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step47.body.html"


def f_url():
    f = Fig("f-url", 270, "網址 http://gateway.test:8000/notes.txt 分成四段。http 決定說什麼話，gateway.test 交給 DNS 查成位址，8000 交給 TCP，/notes.txt 寫在要求裡")
    f.text(20, 26, "一個網址，每一段交給不同的人", "s-head")
    parts = ((20, 120, "http://", None, "說什麼話", "get 自己", "不是 http 就不會"),
             (146, 240, "gateway.test", "dev", "哪一台機器", "DNS（Step 33）", "→ 10.0.2.2"),
             (392, 110, ":8000", "c", "哪一個 port", "TCP（Step 44）", "沒寫就是 80"),
             (508, 200, "/notes.txt", "asm", "要哪一頁", "對方的程式", "沒寫就是 /"))
    for x, w, t, role, what, who, note in parts:
        f.labeled(x, 46, w, 42, t, role=role, title_cls="s-key")
        f.line(x + w / 2, 90, x + w / 2, 116)
        f.ctext(x + w / 2, 136, what, "s-lbl")
        f.ctext(x + w / 2, 156, who, "s-sm")
        f.ctext(x + w / 2, 176, note, "s-sm")
    f.labeled(724, 46, 150, 42, "#part", dashed=True, title_cls="s-key")
    f.ctext(799, 136, "頁裡的哪一段", "s-lbl")
    f.ctext(799, 156, "不送出去", "s-sm")
    f.text(20, 216, "名字還要再用一次：連線是連到位址的，對方看不到你打的是什麼名字，所以要求裡有一行 Host。", "s-sm")
    f.text(20, 236, "一台機器上可以有很多個網站，它就靠這一行決定給哪一個。", "s-sm")
    f.text(20, 256, "最後一段是給瀏覽器捲到某個地方用的，和對方無關。", "s-sm")
    return figure(f, "前三段用來連上，最後一段才是要說的話。")


def f_split():
    f = Fig("f-split", 280, "同一份回應，三次 read 的切法：整份一次、切在兩個換行中間、切在標頭名字中間。get 一次只拿一個 byte，所以三種都讀得一樣")
    f.text(20, 26, "同一份回應，read 可能切在任何地方", "s-head")
    cell = 20
    text = ["2", "0", "0", "\\r", "\\n", "L", "e", "n", ":", "5", "\\r", "\\n", "\\r", "\\n", "h", "e", "l", "l", "o"]
    for k, (name, cuts) in enumerate((("一次全到", ()), ("切在空行中間", (12,)), ("切在名字中間", (7, 13)))):
        y = 48 + k * 58
        f.text(20, y + 22, name, "s-key")
        x = 190
        for i, c in enumerate(text):
            if i in cuts:
                f.line(x + 6, y - 6, x + 6, y + 40, arrow=False, dashed=True)
                x += 14
            f.box(x, y, cell * 1.35, 32, role="asm" if c[0] == "\\" else "dev" if i >= 14 else None, rx=3)
            f.ctext(x + cell * 0.675, y + 21, c, "s-mono")
            x += cell * 1.5
    f.text(20, 236, "藍綠色是換行，連續兩個就是標頭的結尾。綠色是內容。虛線是兩次 read 的交界。", "s-sm")
    f.text(20, 256, "在收到的那一塊裡找「空行」，第二種就找不到了。一次處理一個 byte，交界在哪裡都沒有關係。", "s-sm")
    return figure(f, "把「從哪裡來」和「是什麼意思」分開。")


def f_end():
    f = Fig("f-end", 250, "內容到哪裡結束：有 Content-Length 就數到那麼多；沒有就讀到檔尾。檔尾先到而數量不夠，或連線被切斷，都不算拿到")
    f.labeled(20, 92, 150, 48, "空行之後", sub="全是內容", role=None)
    f.line(170, 110, 228, 62)
    f.line(170, 122, 228, 178)
    f.labeled(230, 38, 230, 48, "有說幾個 byte", sub="Content-Length", role="asm")
    f.labeled(230, 154, 230, 48, "沒有說", sub="對方關了才知道", role="dev")
    f.line(460, 54, 538, 38)
    f.line(460, 70, 538, 94)
    f.labeled(540, 14, 330, 44, "數到了：好了，不用等它關", role="c")
    f.labeled(540, 72, 330, 44, "還沒數到就結束：少了，要說", role="bios")
    f.line(460, 170, 538, 156)
    f.line(460, 186, 538, 212)
    f.labeled(540, 132, 330, 44, "檔尾：只能相信它送完了", role="c")
    f.labeled(540, 190, 330, 44, "被切斷（RST）：一定沒有送完", role="bios")
    return figure(f, "沒有說長度的話，「送完了」和「程式當掉、系統替它關了」看起來一樣。")


def f_layers():
    f = Fig("f-layers", 300, "一個 get 走過的每一層：shell、get、DNS、TCP、IP 與 ARP、網卡，各是哪一章做的")
    f.text(20, 26, "打完 get http://gateway.test:8000/notes.txt > n.txt 之後", "s-head")
    rows = (("shell", "把 fd 1 接到 N.TXT，fork、exec", "Step 24、27", None),
            ("get", "拆網址、送要求、找空行", "這一章", "asm"),
            ("DNS", "gateway.test → 10.0.2.2（UDP）", "Step 33", None),
            ("TCP", "三次握手、byte 流、重送", "Step 44 到 46", "c"),
            ("IP、ARP", "下一站是誰、它的 MAC", "Step 30、31", "c"),
            ("e1000", "描述符環、中斷", "Step 29、30", "dev"))
    for i, (a, b, c, role) in enumerate(rows):
        y = 42 + i * 40
        f.labeled(20, y, 120, 34, a, role=role, title_cls="s-key")
        f.text(160, y + 22, b, "s-lbl")
        f.text(560, y + 22, c, "s-sm")
    return figure(f, "上面兩層在 ring 3，這一章沒有改到 kernel。")


ALL = {"f-url": f_url, "f-split": f_split, "f-end": f_end, "f-layers": f_layers}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
