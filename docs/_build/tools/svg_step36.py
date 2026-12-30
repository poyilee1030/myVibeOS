#!/usr/bin/env python3
"""寫作用：產生 Step 36 章裡的機制圖，寫進 docs/_build/src/step36.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step36.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step36.py f-pte      # 只印一張

這一章的顏色：紫（c）= kernel，藍綠（asm）= 硬碟，綠（dev）= 在頁框裡的頁，橘（bios）= 出錯、衝突；沒有顏色 = ring 3 的程式；虛線 = 空的。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step36.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_idea():
    f = Fig("f-idea", 300, "程式看到的記憶體比頁框多。放不下的頁在硬碟的 swap 區；碰到在硬碟上的頁就 #PF，先把一頁沒在用的搬走，再把要的那一頁讀回來")
    f.text(20, 32, "程式看到的：都是普通的記憶體", "s-head")
    for i in range(10):
        away = i in (3, 6, 7)
        f.labeled(20 + i * 66, 44, 60, 42, f"頁 {i}", role="asm" if away else "dev")
    f.text(700, 70, "10 頁", "s-lbl")
    f.text(20, 142, "頁框：只有 7 個", "s-head")
    for i, p in enumerate((0, 1, 2, 4, 5, 8, 9)):
        f.labeled(20 + i * 66, 154, 60, 42, f"{p}", role="dev")
    f.text(560, 142, "硬碟的 swap 區", "s-head")
    for i, p in enumerate((3, 6, 7, None)):
        f.labeled(560 + i * 66, 154, 60, 42, "空" if p is None else f"{p}", role=None if p is None else "asm", dashed=p is None)
    f.line(484, 166, 556, 166)
    f.line(556, 186, 484, 186)
    f.text(492, 158, "搬走", "s-sm")
    f.text(492, 206, "讀回", "s-sm")
    f.text(20, 250, "程式碰頁 6：#PF。kernel 挑一頁沒在用的寫到硬碟，空出來的頁框拿來放頁 6，回去重做那條指令。", "s-sm")
    f.text(20, 272, "程式完全不知道。差別只有一個：這一次慢了幾毫秒，不是幾奈秒。", "s-sm")
    return figure(f, "記憶體變成硬碟的快取：常用的放在快的地方。")


def f_pte():
    f = Fig("f-pte", 300, "同一個 PTE 的兩種讀法。P = 1：bit 31 到 12 是頁框，CPU 看得懂。P = 0：CPU 一個位元都不看，kernel 拿 bit 31 到 12 記第幾格，bit 11 當記號")
    for y, name, hi, mark, p, role, note in (
            (40, "P = 1", "頁框的位址", "權限、A、D……", "1", "dev", "CPU 自己查：存取成功，順便把 A 設成 1"),
            (150, "P = 0", "swap 區的第幾格", "1 ← bit 11", "0", "asm", "CPU 只看 P，其他 31 個位元不看：直接 #PF")):
        f.text(20, y + 34, name, "s-key")
        f.labeled(100, y, 400, 56, hi, sub="bit 31–12", role=role)
        f.labeled(504, y, 250, 56, mark, sub="bit 11–1", role=role)
        f.labeled(758, y, 60, 56, p, sub="bit 0", role=role)
        f.text(100, y + 76, note, "s-sm")
    f.text(20, 262, "整個 PTE 是 0：這一頁從來沒有過內容，照 VMA 說的補（上兩章）。", "s-sm")
    f.text(20, 284, "P = 0 但是 bit 11 是 1：內容在硬碟上，去那一格讀。", "s-sm")
    return figure(f, "CPU 不要的 31 個位元，剛好放得下「它去哪裡了」。")


def f_disk():
    f = Fig("f-disk", 230, "硬碟的分配：開機程式與 kernel、檔案系統 128 KB、swap 區 2 MB 從 LBA 513 起、最後一個磁區給寫入測試")
    x = 20
    for t, s, w, r in (("Stage 1 + kernel", "LBA 0–256", 170, "c"), ("FAT12", "LBA 257–512", 150, "asm"), ("swap 區：512 格", "LBA 513–4608，2 MB", 400, "asm"), ("測試", "4609", 90, None)):
        f.labeled(x, 40, w, 60, t, sub=s, role=r)
        x += w + 6
    for i in range(10):
        f.labeled(352 + i * 40, 130, 36, 30, str(i) if i < 9 else "…", role="asm" if i in (0, 1, 2, 5) else None, dashed=i not in (0, 1, 2, 5))
    f.line(352, 104, 352, 126, arrow=False)
    f.line(746, 104, 746, 126, arrow=False)
    f.text(20, 150, "一格 = 8 個磁區 = 一頁", "s-lbl")
    f.text(20, 196, "哪一格有人用，只記在記憶體裡（users[512]）。關機之後那些頁的主人都不在了，所以開機時裡面是什麼都沒關係，", "s-sm")
    f.text(20, 216, "寫的時候也不用等硬碟真的寫到碟片上（不 flush）。", "s-sm")
    return figure(f, "swap 區不是檔案系統：沒有名字，也不用活過重開機。")


def f_clock():
    f = Fig("f-clock", 330, "時鐘演算法。指針繞著全部的頁走：A 是 1 就清成 0、放過它；A 是 0 就搬走它。常用的頁在指針再繞回來之前又被用到，A 又是 1")
    lane(f, 12, 130, "指針走過去")
    lane(f, 156, 130, "繞一圈回來")
    names = ("甲", "乙", "丙", "丁", "戊", "己")
    for y, bits, pos, out in ((56, (1, 1, 1, 0, 1, 1), 3, 3), (200, (1, 0, 1, None, 0, 0), 1, 1)):
        for i, (n, b) in enumerate(zip(names, bits)):
            x = 150 + i * 118
            f.labeled(x, y, 104, 50, n if b is not None else "（新的頁）", sub=f"A = {b}" if b is not None else "A = 1",
                      role="bios" if i == out else "dev")
        f.text(150 + pos * 118 + 52, y + 72, "▲ 搬走這一頁", "s-lbl", anchor="middle")
    f.text(150, 46, "甲、乙、丙：A 是 1，清成 0，放過", "s-sm")
    f.text(150, 190, "甲、丙又被用過，A 又是 1；乙從上次清掉到現在都沒有人碰，還是 0", "s-sm")
    f.text(20, 310, "A 是 CPU 設的，每次用到那一頁都會設；kernel 只負責看和清。不用排序，不用記時間。", "s-sm")
    return figure(f, "不找「最久沒用」的，找「繞一圈都沒用」的。")


def f_kinds():
    f = Fig("f-kinds", 330, "每一種頁怎麼騰出來。唯讀的 text 直接丟；私有可寫的頁寫到 swap；COW 與共用的頁不搬；page table 與 kernel 自己的頁不搬")
    for t, x in (("哪一種", 20), ("怎麼辦", 290), ("要用的時候", 560)):
        f.text(x, 32, t, "s-head")
    rows = (("唯讀的 text", "直接丟掉", "從檔案再讀一次", "dev"),
            ("heap、堆疊、.data", "寫到 swap 的一格", "從那一格讀回來", "asm"),
            ("fork 之後還共用的（COW）", "不搬", "一直在頁框裡，分開之後才會搬", None),
            ("MAP_SHARED", "不搬", "一直在頁框裡", None),
            ("page table、kernel 自己的", "不搬", "一直在頁框裡", None))
    for i, (a, b, c, r) in enumerate(rows):
        y = 44 + i * 50
        f.labeled(20, y, 250, 42, a)
        f.labeled(290, y, 250, 42, b, role=r or "bios")
        f.labeled(560, y, 320, 42, c)
    f.text(20, 314, "共用的：指著那個頁框的不只一個 PTE，而指針手上只有一個。kernel 的：它自己的 #PF 沒有人修。", "s-sm")
    return figure(f, "最便宜的一種是「硬碟上本來就有一份」的頁。")


def f_order():
    f = Fig("f-order", 300, "搬走一頁的四步：寫硬碟、改 PTE、清 TLB、還頁框。每一步停下來看，都沒有人會讀到錯的東西")
    steps = (("① 寫硬碟", "還是原本的主人在用", "asm"), ("② 改 PTE", "P = 0，記第幾格", "c"), ("③ 清 TLB", "CPU 忘掉舊的翻譯", "c"), ("④ 還頁框", "現在可以給別人", "dev"))
    for i, (t, s, r) in enumerate(steps):
        x = 20 + i * 220
        f.labeled(x, 40, 190, 62, t, sub=s, role=r, title_cls="s-key")
        if i < 3:
            f.line(x + 190, 71, x + 218, 71)
    rows = (("④ 跑到 ① 前面", "別人把那個頁框清成 0 了，寫到硬碟的是別人的內容"),
            ("② 跑到 ① 前面", "寫失敗的時候，PTE 指著一格垃圾，原本的內容沒有人找得到"),
            ("少了 ③", "主人照舊的翻譯繼續讀寫，那個頁框已經是別人的"))
    for i, (a, b) in enumerate(rows):
        y = 130 + i * 46
        f.labeled(20, y, 190, 36, a, role="bios")
        f.text(230, y + 23, b, "s-lbl")
    f.text(20, 288, "反過來讀回來的時候：先配頁框、讀好，再改 PTE，最後才放掉那一格。", "s-sm")
    return figure(f, "任何一步之前，前一個人都還拿得到對的內容。")


def f_window():
    f = Fig("f-window", 260, "用窗口看別人的頁框。要搬的頁屬於行程 B，現在的 CR3 是 A 的，看不到它；頁框在 6 MB，也不能拿實體位址當指標。kernel 區留一頁虛擬位址，臨時映射到那個頁框")
    f.labeled(20, 40, 210, 60, "A 的位址空間", sub="現在的 CR3", role=None)
    f.labeled(20, 150, 210, 60, "B 的位址空間", sub="CR3 不是它：看不到")
    f.labeled(330, 40, 230, 60, "0xF4000000", sub="kernel 留的一頁：窗口", role="c")
    f.labeled(660, 92, 210, 66, "頁框 0x612000", sub="B 的一頁，在 4 MB 以上", role="dev")
    f.line(230, 70, 328, 70)
    f.text(238, 62, "每個人都有", "s-sm")
    f.path("M560,70 L610,70 L658,112")
    f.path("M230,180 L610,180 L658,142", dashed=True)
    f.text(300, 172, "B 自己的翻譯：換成 B 才用得到", "s-sm")
    f.text(20, 246, "要讀寫哪個頁框，就把窗口映射到那裡。一次只有一個人用：全程關著中斷。", "s-sm")
    return figure(f, "頁框本身沒有名字，要先給它一個位址才碰得到。")


def f_fork():
    f = Fig("f-fork", 310, "fork 的時候頁在硬碟上。兩邊的 PTE 指著同一格，那一格記著有兩個人。先用到的人讀一份自己的，人數減一；最後一個人讀回來之後那一格才空出來")
    lane(f, 12, 128, "fork 剛做完")
    lane(f, 154, 128, "子行程碰了那一頁")
    for y, late in ((44, False), (186, True)):
        f.labeled(150, y, 200, 38, "父行程的 PTE：第 7 格", role="asm")
        f.labeled(150, y + 46, 200, 38, "子行程的 PTE：頁框" if late else "子行程的 PTE：第 7 格", role="dev" if late else "asm")
        f.labeled(480, y + 10, 180, 50, "swap 第 7 格", sub="1 個人" if late else "2 個人", role="asm")
        f.line(350, y + 19, 478, y + 30)
        if late:
            f.labeled(720, y + 40, 150, 40, "新的頁框", role="dev")
            f.path(f"M350,{y + 72} L700,{y + 72} L718,{y + 66}")
        else:
            f.line(350, y + 65, 478, y + 44)
    f.text(20, 304, "這是硬碟上的 copy-on-write。不同的是連讀都要分開：讀回來總得有個頁框放。", "s-sm")
    return figure(f, "一格也可以有兩個主人，數人數就好。")


def f_range():
    f = Fig("f-range", 320, "緩衝區跨兩頁、兩頁都在硬碟上。全部弄進來再抄：弄第二頁時要騰位子，可能把第一頁搬走。一頁一頁做：第一頁弄進來就抄完，之後被搬走也沒關係")
    lane(f, 12, 124, "全部弄進來，再抄")
    lane(f, 150, 124, "弄一頁，抄一頁")
    a = (("弄進第一頁", "asm"), ("弄進第二頁", "asm"), ("第一頁被搬走", "bios"), ("抄：ring 0 的 #PF", "bios"))
    b = (("先看位址對不對", "c"), ("弄進第一頁、抄完", "dev"), ("弄進第二頁、抄完", "dev"), ("好了", None))
    for y, steps in ((52, a), (190, b)):
        for i, (t, r) in enumerate(steps):
            f.labeled(24 + i * 218, y, 190, 48, t, role=r)
            if i < 3:
                f.line(214 + i * 218, y + 24, 240 + i * 218, y + 24)
    f.text(24, 122, "kernel 自己的 #PF 沒有人修：整台停下。機率很低，頁框少的時候才會發生。", "s-sm")
    f.text(24, 260, "「有一頁不對，就一個 byte 都不碰」還在：看位址只查 VMA，不用把頁弄進來。", "s-sm")
    f.text(20, 304, "pipe 不能這樣切（一段資料要連著放），所以它弄完之後再看一遍：少了哪一頁就重來。", "s-sm")
    return figure(f, "檢查和使用之間，不要做會讓檢查作廢的事。")


def f_promise():
    f = Fig("f-promise", 270, "kernel 能答應多少。上一章：答應的不超過空的頁框。現在：空的頁框加上空的 swap 格。兩邊都要扣掉留給 kernel 的 32 個")
    f.text(20, 40, "以前", "s-key")
    f.labeled(100, 18, 60, 36, "32", role="c")
    f.labeled(164, 18, 380, 36, "空的頁框：可以答應", role="dev")
    f.text(20, 100, "現在", "s-key")
    f.labeled(100, 78, 60, 36, "32", role="c")
    f.labeled(164, 78, 380, 36, "空的頁框", role="dev")
    f.labeled(548, 78, 300, 36, "空的 swap 格", role="asm")
    f.line(164, 128, 848, 128, arrow=False)
    f.text(506, 148, "加起來才是可以答應的", "s-lbl", anchor="middle")
    f.text(20, 186, "搬走一頁：頁框多一個、swap 格少一個，總數不變。丟掉一頁 text：頁框多一個，答應的也多一頁。", "s-sm")
    f.text(20, 208, "所以搬來搬去，帳都是平的：答應了的一定給得出來。兩邊都滿了，就是 -12。", "s-sm")
    f.text(20, 246, "Linux 預設會答應得比這多，真的不夠時挑一個行程結束（OOM killer）。", "s-sm")
    return figure(f, "承諾從「有沒有頁框」變成「有沒有地方放」。")


def f_floor():
    f = Fig("f-floor", 300, "為什麼不能讓 kernel 把頁框拿光。頁框 0 個、swap 全滿：要讀回一頁沒有地方放，要搬走一頁也沒有格子，兩邊互相等。留幾個空的頁框就轉得動")
    lane(f, 12, 112, "kernel 拿光")
    lane(f, 138, 112, "留 8 個")
    f.labeled(150, 44, 200, 56, "空的頁框：0", sub="讀回來沒地方放", role="bios")
    f.labeled(480, 44, 200, 56, "空的 swap 格：0", sub="搬走沒地方放", role="bios")
    f.line(350, 62, 478, 62)
    f.line(480, 82, 352, 82)
    f.text(415, 116, "互相等", "s-sm", anchor="middle")
    f.labeled(150, 170, 200, 56, "空的頁框：8", role="dev")
    f.labeled(480, 170, 200, 56, "空的 swap 格：0")
    f.labeled(720, 170, 160, 56, "讀完就空一格", role="asm")
    f.line(350, 198, 478, 198)
    f.line(680, 198, 718, 198)
    f.text(20, 280, "讀回一頁 → 那一格空了 → 可以搬走別的一頁 → 又有空的頁框。一直換得下去，只是慢。", "s-sm")
    return figure(f, "像推盤遊戲：要有一格空的，其他的才動得了。")


FIGS = [f_idea, f_pte, f_disk, f_clock, f_kinds, f_order, f_window, f_fork, f_range, f_promise, f_floor]

if __name__ == "__main__":
    figs = {}
    for fn in FIGS:
        h = fn()
        figs[h.split('id="')[1].split('"')[0]] = h
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
