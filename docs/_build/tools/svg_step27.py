#!/usr/bin/env python3
"""寫作用：產生 Step 27 章裡的機制圖，寫進 docs/_build/src/step27.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step27.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step27.py f-ring     # 只印一張

這一章的顏色：綠（dev）= 寫的那一邊（cat），藍綠（asm）= 讀的那一邊（wc），紫（c）= kernel 與 pipe，橘（bios）= 出錯或忘了做的地方。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step27.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_line():
    f = Fig("f-line", 262, "cat notes.txt | wc 接起來的樣子。鍵盤到 cat 的 fd 0；cat 從檔案讀，寫到 fd 1，fd 1 指到 pipe 的寫端；"
            "kernel 裡的 pipe 有 512 bytes；wc 的 fd 0 是 pipe 的讀端，fd 1 是螢幕。兩個程式的 fd 2 都還是螢幕")
    f.labeled(20, 60, 150, 60, "NOTES.TXT", sub="1600 bytes", role="c")
    f.labeled(230, 40, 170, 100, "CAT.ELF", sub="write(1, …)", role="dev", title_cls="s-key", sub_cls="s-mono")
    f.labeled(460, 60, 130, 60, "pipe", sub="512 bytes", role="c", title_cls="s-key")
    f.labeled(650, 40, 120, 100, "WC.ELF", sub="read(0, …)", role="asm", title_cls="s-key", sub_cls="s-mono")
    f.labeled(810, 60, 70, 60, "螢幕", role="c")
    f.line(170, 90, 228, 90)
    f.line(400, 90, 458, 90)
    f.line(590, 90, 648, 90)
    f.line(770, 90, 808, 90)
    f.text(406, 80, "fd 1", "s-key")
    f.text(600, 80, "fd 0", "s-key")
    f.text(772, 80, "fd 1", "s-key")
    f.path("M315,140 L315,200 L845,200 L845,122", dashed=True)
    f.path("M710,140 L710,186 L835,186 L835,122", dashed=True)
    f.text(330, 194, "fd 2：錯誤訊息，還是到螢幕", "s-sm")
    f.text(20, 240, "cat 寫的還是 fd 1，wc 讀的還是 fd 0；換掉的是那兩個號碼指到的東西。", "s-sm")
    return figure(f, "兩個程式都不知道有 pipe。這一章的圖：綠色是寫的那邊、藍綠是讀的那邊、紫色是 kernel、橘色是出錯或忘了做的地方。")


def f_table():
    f = Fig("f-table", 350, "fd 表是間接的。左邊是 cat 的 fd 表，0、1、2、3 四格；中間是開檔物件，有主控台、pipe 寫端、FAT 檔案三種；右邊是實際的東西。"
            "write(1) 先查 fd 1 指到哪個開檔物件，再照種類分派到 console_write、pipe_write 或寫 FAT")
    f.text(30, 26, "cat 的 fd 表", "s-head")
    f.text(300, 26, "struct file（kind）", "s-head")
    f.text(640, 26, "分派到", "s-head")
    for i in range(4):
        f.labeled(30, 40 + i * 62, 130, 46, f"files[{i}]", role="dev", title_cls="s-mono")
    objs = [(40, "FILE_CONSOLE", "大家共用一個", "console_read / console_write", "鍵盤、螢幕"),
            (133, "FILE_PIPE_WRITE", "只能寫", "pipe_write", "kernel 裡的環"),
            (226, "FILE_FAT", "f、off", "do_read / do_write", "拿著 fat_lock")]
    for y, k, s, d, w in objs:
        f.labeled(300, y, 230, 56, k, sub=s, role="c", title_cls="s-key")
        f.labeled(640, y, 240, 56, d, sub=w, role="c", title_cls="s-mono")
        f.line(530, y + 28, 638, y + 28)
    f.path("M160,63 L298,63")
    f.path("M160,125 L230,125 L230,161 L298,161")
    f.path("M160,187 L250,187 L250,82 L298,82")
    f.path("M160,249 L298,249")
    f.text(30, 328, "Step 26 之前 0、1、2 寫死在 sys_read、sys_write 裡，根本不查表，所以換不掉。", "s-sm")
    return figure(f, "多查一次表，就多一個可以換的地方。")


def f_ring():
    f = Fig("f-ring", 300, "pipe 的環狀緩衝區，512 格。head 是總共寫進來的 byte 數，tail 是總共讀走的，兩個都一直往上加；位置是它們除以 512 的餘數。"
            "例子：head 是 700、tail 是 400，裝著 300 個；從第 400 格到第 511 格是 112 個，繞回來第 0 到 187 格是 188 個")
    f.raw('<rect class="s-box r-asm" x="40" y="70" width="301" height="50" rx="3"/>')
    f.raw('<rect class="s-box" x="341" y="70" width="339" height="50" rx="3" fill-opacity="0.35"/>')
    f.raw('<rect class="s-box r-asm" x="680" y="70" width="179" height="50" rx="3"/>')
    f.ctext(190, 100, "後半：188 bytes", "s-lbl")
    f.ctext(510, 100, "空的：212 bytes", "s-sm")
    f.ctext(770, 100, "前半：112 bytes", "s-lbl")
    f.text(40, 140, "0", "s-mono")
    f.text(859, 140, "511", "s-mono", anchor="end")
    f.line(341, 40, 341, 66)
    f.ctext(341, 32, "head = 700（第 188 格）", "s-key")
    f.line(680, 40, 680, 66)
    f.ctext(680, 32, "tail = 400（第 400 格）", "s-key")
    f.labeled(40, 172, 390, 46, "head − tail = 300：裝著幾個", role="c")
    f.labeled(470, 172, 390, 46, "PIPE_SIZE − 300 = 212：還能放幾個", role="c")
    f.labeled(40, 232, 390, 46, "差是 0 → 空的，讀的人睡", role="asm")
    f.labeled(470, 232, 390, 46, "差是 512 → 滿的，寫的人睡", role="dev")
    return figure(f, "兩個一直往上加的計數器，不會搞混「空的」和「滿的」。資料跨過尾巴時分兩段抄。")


def f_flow():
    f = Fig("f-flow", 330, "1600 bytes 經過 512 bytes 的緩衝區。寫的人放滿 512、睡著；讀的人讀走 100、叫醒寫的人；寫的人補 100、又滿了、再睡。"
            "這樣來回，最後寫的人寫完、關掉寫端；讀的人讀完剩下的，再讀得到 0")
    lane(f, 14, 96, "寫的人：write(p[1], big, 1600)")
    lane(f, 122, 60, "環裡有幾個")
    lane(f, 194, 96, "讀的人：read(p[0], got, 100)")
    w = [(40, 120, "放 512", "dev", 0), (168, 110, "滿了，睡", "bios", 1), (286, 90, "補 100", "dev", 0), (384, 90, "滿了，睡", "bios", 1),
         (482, 60, "……", None, 1), (550, 110, "放最後一批", "dev", 0), (668, 100, "close", "dev", 0)]
    for x, wd, t, r, d in w:
        f.labeled(x, 44, wd, 44, t, role=r, dashed=bool(d))
    for x, wd, t in [(40, 240, "512"), (286, 60, "412"), (352, 124, "512"), (482, 60, "…"), (550, 218, "剩下的"), (776, 104, "0")]:
        f.labeled(x, 144, wd, 30, t, role="c", title_cls="s-mono")
    for x, wd, t, r in [(200, 80, "拿 100", "asm"), (398, 78, "拿 100", "asm"), (482, 60, "……", None), (600, 168, "拿到剩下的", "asm"), (776, 104, "read = 0", "asm")]:
        f.labeled(x, 226, wd, 44, t, role=r)
    f.line(260, 224, 296, 90)
    f.text(20, 316, "每一次叫醒之後都從頭檢查：醒來可能是有空位，也可能是對方關掉了。", "s-sm")
    return figure(f, "資料可以比緩衝區大很多；快的那一邊自動等慢的那一邊。")


def f_ends():
    rows = [("空的，寫端還開著", "睡", "asm"), ("空的，寫端全關了", "0（檔尾）", "asm"), ("有 5 個，要 100 個", "5", "asm")]
    rows2 = [("滿了，讀端還開著", "睡", "dev"), ("讀端全關了", "-32（EPIPE）", "bios"), ("寫了 512，讀端才關", "512，下一次 -32", "bios")]
    f = Fig("f-ends", 226, "讀與寫的規則。讀：空的而寫端還開著就睡；空的而寫端全關回 0，就是檔尾；有 5 個要 100 個，回 5。"
            "寫：滿了而讀端還開著就睡；讀端全關回負 32；寫了一部分讀端才關，回寫了幾個，下一次才回負 32")
    f.text(30, 26, "read", "s-head")
    f.text(470, 26, "write", "s-head")
    for c, rs in enumerate((rows, rows2)):
        x = 30 + c * 440
        for i, (a, b, role) in enumerate(rs):
            y = 40 + i * 58
            f.labeled(x, y, 210, 46, a)
            f.labeled(x + 240, y, 170, 46, b, role=role, title_cls="s-key")
            f.line(x + 210, y + 23, x + 238, y + 23)
    return figure(f, "讀的人看寫端、寫的人看讀端：各看各的對面還在不在。")


def f_leak():
    f = Fig("f-leak", 330, "誰手上還有寫端。fork 之後，pipe 的寫端有兩個人拿著：shell 與 cat。上半：shell 關掉自己那一份，cat 結束之後 refs 到 0，wc 讀到檔尾。"
            "下半：shell 忘了關，cat 結束了 refs 還是 1，wc 一直睡，shell 又在等 wc，兩個都卡住")
    for k, (y, title, ok) in enumerate(((10, "每個用不到的寫端都關了", True), (170, "shell 忘了關自己那一份", False))):
        lane(f, y, 146, title)
        f.labeled(30, y + 34, 150, 44, "cat：fd 1", sub="結束時自動關", role="dev")
        f.labeled(30, y + 90, 150, 44, "shell：p[1]", sub="關了" if ok else "還開著", role="c" if ok else "bios", dashed=ok)
        f.labeled(270, y + 60, 170, 50, "寫端 refs", sub="2 → 1 → 0" if ok else "2 → 1", role="c", sub_cls="s-mono")
        f.line(180, y + 56, 268, y + 78)
        f.line(180, y + 112, 268, y + 94, dashed=ok)
        f.labeled(500, y + 60, 170, 50, "wc 的 read", sub="回 0：檔尾" if ok else "睡著，等一個不會來的 byte", role="asm" if ok else "bios")
        f.line(440, y + 85, 498, y + 85)
        f.labeled(720, y + 60, 160, 50, "印 30 335 1600" if ok else "shell 也在等 wc", role="asm" if ok else "bios")
        f.line(670, y + 85, 718, y + 85)
    return figure(f, "檔尾不是一個字元，是「再也沒有人能寫」這件事。少關一個，檔尾就不會來。")


def f_dup2():
    f = Fig("f-dup2", 330, "子行程在 fork 與 exec 之間做的三步。一開始 fd 1 指到主控台，p[0] 是 3、p[1] 是 4。dup2(4, 1) 之後 fd 1 也指到 pipe 寫端。"
            "關掉 3 和 4 之後，只剩 fd 1 指著寫端。exec 之後程式換了，fd 表還在")
    cols = [("① fork 剛回來", ["主控台", "主控台", "主控台", "讀端", "寫端"]),
            ("② dup2(4, 1)", ["主控台", "寫端", "主控台", "讀端", "寫端"]),
            ("③ close(3)、close(4)", ["主控台", "寫端", "主控台", "", ""]),
            ("④ exec CAT.ELF", ["主控台", "寫端", "主控台", "", ""])]
    for c, (t, cells) in enumerate(cols):
        x = 70 + c * 208
        f.text(x, 28, t, "s-head")
        for i, v in enumerate(cells):
            y = 44 + i * 48
            if c == 0:
                f.text(24, y + 25, f"fd {i}", "s-key")
            role = None if not v else ("c" if v == "主控台" else ("dev" if v == "寫端" else "asm"))
            f.labeled(x, y, 180, 40, v or "（關了）", role=role, faint=not v, dashed=not v)
    f.text(24, 310, "①–③ 跑的還是 shell 的程式碼；④ 之後才是 cat，它一看 fd 1 就是寫端。", "s-sm")
    return figure(f, "fork 和 exec 分開，就是為了中間這幾步。")


def f_shell():
    f = Fig("f-shell", 372, "shell 執行三段管線 cat notes.txt | cat | wc 的步驟。每一段：建 pipe、fork、父行程關掉用完的端；把讀端留給下一段當輸入。"
            "全部啟動之後，才依序 wait 每一個子行程")
    lane(f, 14, 180, "shell（迴圈，每一段做一次）")
    for i, (a, b) in enumerate((("pipe A、fork", "關 A 的寫端"), ("pipe B、fork", "關 A 的讀端、B 的寫端"), ("fork", "關 B 的讀端"))):
        x = 30 + i * 226
        f.labeled(x, 46, 206, 44, a, role="c")
        f.labeled(x, 98, 206, 44, b, role="c", dashed=True)
        if i < 2:
            f.line(x + 206, 68, x + 224, 68)
    f.labeled(708, 46, 172, 96, "wait × 3", sub="全部啟動之後才等", role="c")
    f.line(688, 68, 706, 68)
    f.text(30, 176, "手上每一端，用完馬上關", "s-sm")
    names = [("cat notes.txt", "0 = 主控台，1 = A 寫", "dev"), ("cat", "0 = A 讀，1 = B 寫", "dev"), ("wc", "0 = B 讀，1 = 主控台", "asm")]
    for i, (n, s, r) in enumerate(names):
        x = 30 + i * 226
        f.labeled(x, 236, 206, 56, n, sub=s, role=r, title_cls="s-key")
        f.line(x + 103, 196, x + 103, 234)
        if i < 2:
            f.line(x + 206, 264, x + 224, 264)
    f.labeled(30, 316, 432, 40, "✗ 啟動一個就等一個：第一個 cat 寫滿 512 就睡，沒有人來讀", role="bios")
    return figure(f, "管線裡的程式是同時在跑的，不是一個做完換下一個。")


def f_split():
    f = Fig("f-split", 250, "shell 怎麼切一行。輸入是 cat notes.txt|wc > n。先照直線切成兩段，再在每一段裡找大於符號，最後照空白切參數。得到第一段 argv 是 cat、notes.txt；第二段 argv 是 wc，輸出檔是 n")
    f.labeled(30, 20, 840, 40, "cat notes.txt|wc > n", role="c", title_cls="s-key")
    f.labeled(30, 100, 400, 44, "cat notes.txt", sub=None, role="dev", title_cls="s-mono")
    f.labeled(470, 100, 400, 44, "wc > n", role="asm", title_cls="s-mono")
    f.line(230, 60, 230, 98)
    f.line(670, 60, 670, 98)
    f.ctext(450, 86, "① 照 | 切", "s-lbl")
    f.labeled(30, 184, 400, 46, "argv = { \"cat\", \"notes.txt\", 0 }", role="dev", title_cls="s-mono")
    f.labeled(470, 184, 230, 46, "argv = { \"wc\", 0 }", role="asm", title_cls="s-mono")
    f.labeled(716, 184, 154, 46, "out = \"n\"", role="bios", title_cls="s-mono")
    f.line(230, 144, 230, 182)
    f.line(585, 144, 585, 182)
    f.line(793, 144, 793, 182)
    f.ctext(450, 170, "② 找 >，③ 照空白切", "s-lbl")
    return figure(f, "記號的位置直接改成 0，字串就斷開了，所以 | 前後不需要空白。")


def f_stderr():
    f = Fig("f-stderr", 226, "cat nosuch.txt | wc。cat 的錯誤訊息寫到 fd 2，到螢幕；fd 1 接著 pipe，一個字都沒寫。wc 讀到 0，印 0 0 0。如果錯誤訊息也寫到 fd 1，wc 會數到 1 行 5 個字")
    f.labeled(30, 70, 190, 60, "cat nosuch.txt", sub="檔案不存在", role="dev", title_cls="s-key")
    f.labeled(360, 70, 130, 60, "pipe", sub="0 bytes", role="c")
    f.labeled(560, 70, 130, 60, "wc", role="asm", title_cls="s-key")
    f.labeled(750, 70, 130, 60, "螢幕", role="c")
    f.line(220, 100, 358, 100)
    f.line(490, 100, 558, 100)
    f.line(690, 100, 748, 100)
    f.text(240, 90, "fd 1：沒有東西", "s-sm")
    f.text(694, 90, "0 0 0", "s-key")
    f.path("M125,130 L125,180 L815,180 L815,132")
    f.text(260, 172, "fd 2：cat: nosuch.txt: no such file", "s-key")
    return figure(f, "資料走 fd 1、給人看的話走 fd 2，接上管線才不會混在一起。")


FIGS = [f_line, f_table, f_ring, f_flow, f_ends, f_leak, f_dup2, f_shell, f_split, f_stderr]

if __name__ == "__main__":
    figs = {fn.__name__.replace("_", "-"): fn() for fn in FIGS}
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
