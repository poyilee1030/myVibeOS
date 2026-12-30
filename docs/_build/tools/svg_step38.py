#!/usr/bin/env python3
"""寫作用：產生 Step 38 章裡的機制圖，寫進 docs/_build/src/step38.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step38.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step38.py f-tree     # 只印一張

這一章的顏色：紫（c）= kernel 記憶體裡的東西，藍綠（asm）= 硬碟上的目錄，綠（dev）= 對的結果、檔案，橘（bios）= 出錯；沒有顏色 = ring 3 的程式；虛線 = 空的。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step38.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_tree():
    f = Fig("f-tree", 330, "目錄樹在硬碟上的樣子。根目錄在固定的磁區 5 到 8，裡面的 DOCS 指到 cluster 37；cluster 37 是 DOCS 目錄，裡面的 DEEP 指到 cluster 51；cluster 51 裡的 NOTES.TXT 指到 cluster 58")
    f.text(20, 30, "根目錄：磁區 5–8，固定大小", "s-head")
    f.text(350, 30, "/DOCS：cluster 37", "s-head")
    f.text(640, 30, "/DOCS/DEEP：cluster 51", "s-head")
    root = (("NOTES.TXT → 2", None), ("README.TXT → 30", None), ("DOCS（目錄）→ 37", "asm"), ("HELLO.ELF → 65", None), ("……", None))
    docs = ((". → 37", "asm"), (".. → 0", "asm"), ("PATHS.TXT → 44", None), ("DEEP（目錄）→ 51", "asm"), ("空的", "e"))
    deep = ((". → 51", "asm"), (".. → 37", "asm"), ("NOTES.TXT → 58", None), ("空的", "e"), ("空的", "e"))
    for x, w, rows in ((20, 240, root), (350, 220, docs), (640, 240, deep)):
        for i, (t, role) in enumerate(rows):
            f.labeled(x, 44 + 40 * i, w, 34, t, role=None if role == "e" else role, dashed=role == "e")
    f.path("M260,141 L305,141 L305,61 L348,61")
    f.path("M570,181 L605,181 L605,61 L638,61")
    f.text(20, 276, "三個目錄的格式一模一樣：一格 32 bytes，名字、屬性、第一個 cluster、大小。", "s-sm")
    f.text(20, 298, "根目錄沒有自己的 cluster 號碼，也沒有 . 和 ..。程式裡用 0 代表它；硬碟上「.. 指到根目錄」寫的也是 0。", "s-sm")
    f.text(20, 320, "兩個 NOTES.TXT 是兩個檔案：名字一樣，在不同的目錄裡，內容在不同的 cluster。", "s-sm")
    return figure(f, "樹不是另外存的：每個目錄只知道自己的下一層，合起來就是樹。")


def f_walk():
    f = Fig("f-walk", 250, "走 ../../readme.txt，從 DEEP 走起。第一段 .. 在 cluster 51 裡找到，指到 37；第二段 .. 在 cluster 37 裡找到，寫 0，就是根目錄；最後一段 README.TXT 在根目錄裡找")
    f.text(20, 30, "../../readme.txt，目前的目錄是 51", "s-head")
    xs = (20, 320, 620)
    for x, d, name in zip(xs, ("目錄 51", "目錄 37", "目錄 0（根）"), ("..", "..", "README.TXT")):
        f.labeled(x, 50, 200, 46, d, sub="讀進來一格一格看", role="asm")
        f.line(x + 100, 96, x + 100, 126)
        f.labeled(x, 128, 200, 40, f"找 {name}", role="c")
    f.path("M220,148 L270,148 L270,73 L318,73")
    f.path("M520,148 L570,148 L570,73 L618,73")
    f.text(248, 192, "找到：37", "s-sm", anchor="middle")
    f.text(548, 192, "找到：0", "s-sm", anchor="middle")
    f.text(720, 192, "找到：大小 131，cluster 30", "s-sm", anchor="middle")
    f.text(20, 230, "走到最後一段「之前」就停：建檔的時候，最後一段還不存在。中間任何一段不是目錄，就回 -20。", "s-sm")
    return figure(f, "路徑不會一次查完，是一段一段問：這個目錄裡有沒有叫這個名字的？")


def f_names():
    f = Fig("f-names", 250, "路徑的寫法。斜線開頭從根目錄走起，不然從目前的目錄走起；點是自己，點點是上一層；重複的斜線當成一個；結尾的斜線表示一定要是目錄")
    f.text(20, 30, "目前在 /DOCS，下面每一條都是同一個檔案", "s-head")
    rows = (("/docs/deep/notes.txt", "「/」開頭：從根目錄走起，不看目前在哪裡"),
            ("deep/notes.txt", "從目前的目錄走起"),
            ("./deep/../deep//notes.txt", ". 是自己，.. 是上一層；多的 / 當成一個"),
            ("../DOCS/Deep/NOTES.TXT", "大小寫一樣：FAT 只存大寫"))
    for i, (p, t) in enumerate(rows):
        f.labeled(20, 44 + 42 * i, 310, 34, p, role="dev")
        f.text(350, 66 + 42 * i, t, "s-sm")
    f.text(20, 236, "notes.txt/ 不一樣：結尾有 /，就是說它是目錄。它不是，回 -20。", "s-sm")
    return figure(f, "同一個檔案有很多條路徑，但是只有一個「哪個目錄的第幾項」。")


def f_id():
    f = Fig("f-id", 270, "兩個目錄裡各有一個 X.TXT，都是第 2 項。只比第幾項：開著 D1 的，連 D2 的也不准刪。目錄和第幾項一起比：分得開")
    lane(f, 12, 104, "只記「第 2 項」")
    lane(f, 130, 104, "記「目錄 6 的第 2 項」")
    for y, a, b, r in ((40, "開著：第 2 項", "要刪：第 2 項", "bios"), (158, "開著：目錄 6，第 2 項", "要刪：目錄 7，第 2 項", "dev")):
        f.labeled(150, y, 210, 52, a, sub="/D1/X.TXT", role="c")
        f.labeled(400, y, 210, 52, b, sub="/D2/X.TXT")
        f.line(610, y + 26, 658, y + 26)
        f.labeled(660, y, 210, 52, "一樣：不准刪" if r == "bios" else "不一樣：可以刪", sub="-16，刪不掉" if r == "bios" else "0", role=r)
    f.text(20, 260, "檔案開著，它的目錄就不是空的、刪不掉，所以「目錄 6」不會換成別的目錄。", "s-sm")
    return figure(f, "一個檔案的身分是兩個數字；只有根目錄的時候，第一個數字省得掉。")


def f_cwd():
    f = Fig("f-cwd", 270, "目前的目錄記在 PCB。cd 是內建指令：shell 自己呼叫 chdir，改的是 shell 的。cd 在管線裡：子行程抄了一份，改的是子行程的，它結束就沒了")
    lane(f, 12, 100, "cd docs")
    lane(f, 126, 100, "cd docs | cat")
    f.labeled(200, 40, 200, 52, "shell 的 PCB", sub="cwd：0 → 37", role="c")
    f.line(400, 66, 468, 66)
    f.labeled(470, 40, 230, 52, "shell 在 /DOCS", role="dev")
    f.labeled(200, 154, 200, 52, "shell 的 PCB", sub="cwd：0", role="c")
    f.line(400, 180, 468, 180)
    f.text(434, 170, "fork", "s-sm", anchor="middle")
    f.labeled(470, 154, 200, 52, "子行程的 PCB", sub="cwd：0 → 37", role="c")
    f.line(670, 180, 728, 180)
    f.labeled(730, 154, 140, 52, "結束了", dashed=True)
    f.text(20, 256, "所以 cd 不能是一個放在硬碟上的程式：CD.ELF 只會換掉它自己的目錄，然後就結束了。", "s-sm")
    return figure(f, "fork 抄走一份目前的目錄；之後各走各的。")


def f_order():
    f = Fig("f-order", 280, "mkdir 的三個步驟。先寫新目錄自己的 cluster，再寫 FAT，最後才在上一層加一項。斷在前兩步之後，最壞是漏掉一個 cluster；順序反過來，上一層會指到一塊沒清過的 cluster")
    lane(f, 12, 106, "先做裡面的")
    lane(f, 132, 106, "先做外面的")
    a = (("① 新的 cluster", "清成 0，寫 . 與 .."), ("② FAT", "這個 cluster 有人用"), ("③ 上一層加一項", "WORK → 59"))
    b = (("① 上一層加一項", "WORK → 59"), ("斷電", "cluster 59 還沒清"), ("下次開機", "舊檔案當成目錄項"))
    for y, row, bad in ((44, a, False), (164, b, True)):
        for i, (t, s) in enumerate(row):
            f.labeled(150 + 245 * i, y, 210, 54, t, sub=s, role="bios" if bad and i else "asm")
            if i:
                f.line(116 + 245 * i, y + 27, 148 + 245 * i, y + 27)
    f.text(20, 266, "斷在 ② 之後：FAT 說 59 有人用，但是沒有人指到它。漏掉 512 bytes，沒有東西是壞的（Step 39 連這個也不會漏）。", "s-sm")
    return figure(f, "先把東西準備好，最後才讓別人看得到。")


def f_grow():
    f = Fig("f-grow", 260, "目錄裝滿一個 cluster 就再接一個。一個 cluster 512 bytes，16 項，扣掉 . 和 .. 是 14 個檔案。第 15 個檔案要新的 cluster，FAT 裡把它接在後面")
    f.labeled(30, 44, 330, 50, "cluster 6：. .. F00 …… F13", sub="16 項，滿了", role="asm")
    f.labeled(500, 44, 330, 50, "cluster 21：F14 ……", sub="先清成 0，再接上去", role="asm")
    f.line(360, 69, 498, 69)
    f.text(429, 60, "FAT[6] = 21", "s-sm", anchor="middle")
    for i in range(16):
        f.labeled(30 + 20.6 * i, 120, 19, 30, "·" if i > 1 else "", role="asm")
        f.box(500 + 20.6 * i, 120, 19, 30, role="asm" if i == 0 else None, dashed=i > 0)
    f.text(30, 180, "第 0 到 15 項", "s-sm")
    f.text(500, 180, "第 16 到 31 項", "s-sm")
    f.text(20, 216, "第 i 項在哪裡：走 i / 16 步 FAT，再看 i % 16 格。FAT 在記憶體裡，走路不用讀硬碟。", "s-sm")
    f.text(20, 240, "根目錄不行：它在固定的地方，後面馬上就是資料區，64 項滿了就是 -28。", "s-sm")
    return figure(f, "目錄變長，和檔案變長是同一件事：鏈的尾巴再接一個 cluster。")


def f_busy():
    f = Fig("f-busy", 250, "有人在裡面的目錄被刪掉。cluster 15 還回去，但是那個行程的 cwd 還是 15。它建的檔案寫進一個沒有人指到的目錄")
    f.labeled(30, 50, 220, 56, "行程 A 的 PCB", sub="cwd = 15", role="c")
    f.labeled(340, 50, 220, 56, "cluster 15", sub="曾經是 /D3", role="bios")
    f.line(250, 78, 338, 78)
    f.labeled(650, 50, 220, 56, "根目錄", sub="D3 那一項刪掉了", role="asm")
    f.line(650, 92, 562, 92, dashed=True)
    f.text(606, 118, "不再指過來", "s-sm", anchor="middle")
    f.text(20, 160, "A 建 late.txt：目錄項寫進 cluster 15，成功了，可是從根目錄永遠走不到它。", "s-sm")
    f.text(20, 184, "更糟的是 cluster 15 可能已經給了別的檔案：A 的目錄項會寫進那個檔案的內容裡。", "s-sm")
    f.text(20, 220, "所以刪之前問一遍：有沒有還活著的行程，目前的目錄就是它？有就回 -16。", "s-sm")
    return figure(f, "cwd 也是一種「開著」。")


def f_getcwd():
    f = Fig("f-getcwd", 280, "從 cluster 51 問出 /DOCS/DEEP。看 51 的 .. 是 37，到 37 裡找第一個 cluster 是 51 的那一項，叫 DEEP；再看 37 的 .. 是 0，到根目錄裡找指到 37 的，叫 DOCS。名字從尾巴往前寫")
    for x, d, up, name in ((30, "51", "37", "DEEP"), (330, "37", "0", "DOCS")):
        f.labeled(x, 40, 240, 40, f"目錄 {d}：.. 是 {up}", role="asm")
        f.line(x + 120, 80, x + 120, 104)
        f.labeled(x, 106, 240, 40, f"到 {up} 裡找：誰指到 {d}？", role="c")
        f.line(x + 120, 146, x + 120, 170)
        f.labeled(x, 172, 240, 36, f"/{name}", role="dev")
    f.path("M270,60 L328,60")
    f.labeled(640, 40, 230, 40, "目錄 0：到頂了", role="asm")
    f.path("M570,60 L638,60")
    f.labeled(640, 172, 230, 36, "/DOCS/DEEP", role="dev")
    f.path("M570,190 L638,190")
    f.text(20, 244, "名字是從尾巴開始知道的，所以從緩衝區的最後面往前寫，寫完再搬到開頭。", "s-sm")
    f.text(20, 266, "PCB 只記一個數字，不記字串：上面的目錄就算改了名字，問出來的也是新的。", "s-sm")
    return figure(f, "名字不在目錄自己身上，在上一層那裡。")


def f_path():
    f = Fig("f-path", 230, "shell 怎麼從指令的名字找到程式。沒有斜線就到根目錄找，有斜線就照路徑走")
    for y, cmd, path, note in ((44, "wc notes.txt", "/wc.ELF", "沒有 /：前面補一個 /，到根目錄找"),
                               (94, "./hello", "./hello.ELF", "有 /：照路徑走，從目前的目錄"),
                               (144, "../tools/x", "../tools/x.ELF", "最後一段沒有 . 才補 .ELF，前面的 .. 不算")):
        f.labeled(20, y, 170, 36, cmd)
        f.line(190, y + 18, 238, y + 18)
        f.labeled(240, y, 200, 36, path, role="c")
        f.text(460, y + 23, note, "s-sm")
    f.text(20, 214, "參數不改：notes.txt 還是從目前的目錄找，那是 wc 自己去 open 的。", "s-sm")
    return figure(f, "只有一個地方可以找的 PATH。")


FIGS = [f_tree, f_walk, f_names, f_id, f_cwd, f_busy, f_order, f_grow, f_getcwd, f_path]

if __name__ == "__main__":
    figs = {}
    for fn in FIGS:
        h = fn()
        figs[h.split('id="')[1].split('"')[0]] = h
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
