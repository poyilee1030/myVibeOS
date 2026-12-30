#!/usr/bin/env python3
"""寫作用：產生 Step 34 章裡的機制圖，寫進 docs/_build/src/step34.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step34.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step34.py f-map      # 只印一張

這一章的顏色：紫（c）= kernel，藍綠（asm）= 答應了、還沒配的頁，綠（dev）= 真的有頁框的頁，橘（bios）= 沒有人答應過的位址、出錯；沒有顏色 = ring 3 的程式。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step34.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def cells(f, x, y, roles, w=34, h=34):
    for i, r in enumerate(roles):
        f.box(x + i * (w + 4), y, w, h, role=r, rx=4, dashed=r in (None, "asm"))


def f_two():
    f = Fig("f-two", 330, "兩份記錄。VMA 表說 0x40004000 到 0x40384000 是 heap、可以寫；page table 說這 896 頁裡目前只有三頁有頁框。sbrk 只改第一份，第一次碰到才補第二份")
    f.labeled(20, 50, 250, 84, "VMA 表", sub="這段位址是不是你的？", role="c", title_cls="s-key")
    f.text(20, 162, "heap　3.5 MB　可寫", "s-lbl")
    f.text(20, 186, "sbrk 改的是這一份", "s-sm")
    f.labeled(630, 50, 250, 84, "page table", sub="這一頁有頁框嗎？", role="c", title_cls="s-key")
    f.text(630, 162, "896 頁裡有 3 頁", "s-lbl")
    f.text(630, 186, "第一次碰到才補這一份", "s-sm")
    f.labeled(350, 60, 200, 64, "heap 的一頁", sub="同一個位址，問兩個問題")
    f.line(350, 92, 272, 92)
    f.line(550, 92, 628, 92)
    f.text(20, 232, "896 頁", "s-lbl")
    cells(f, 110, 212, ["dev", "asm", "asm", "asm", "dev", "asm", "asm", "asm", "asm", "asm", "dev", "asm", "asm", "asm", "asm", "asm", "asm", "asm", "asm", "asm"])
    cells(f, 110, 270, ["dev"], w=26, h=22)
    f.text(150, 286, "寫過：有頁框", "s-sm")
    cells(f, 300, 270, ["asm"], w=26, h=22)
    f.text(340, 286, "答應了，還沒配", "s-sm")
    f.text(20, 318, "之前的 sbrk 兩份一起改：896 個頁框當場拿走，用不用得到都一樣。", "s-sm")
    return figure(f, "「這是你的」和「這裡有東西」，從這一章起是兩件事。")


def f_count():
    f = Fig("f-count", 270, "同一段程式，空頁框與答應的頁數怎麼變。sbrk 3.5 MB：空頁框不變，答應多 896；寫三頁：空頁框少三，答應少三；讀十頁：各少十")
    cols = (("做什麼", 20, 250), ("空頁框", 330, 150), ("答應了、還沒配", 540, 170), ("相減：還能答應的", 750, 130))
    for t, x, w in cols:
        f.text(x, 34, t, "s-head")
    rows = (("sbrk(3.5 MB)", "不變", "＋896", "－896"), ("寫其中 3 頁", "－3", "－3", "不變"), ("讀 10 頁沒寫過的", "－10", "－10", "不變"), ("結束", "＋13", "－883", "＋896"))
    for i, (a, b, c, d) in enumerate(rows):
        y = 48 + i * 46
        f.labeled(20, y, 270, 38, a)
        f.labeled(330, y, 150, 38, b, role="dev", title_cls="s-key")
        f.labeled(540, y, 170, 38, c, role="asm", title_cls="s-key")
        f.labeled(750, y, 130, 38, d, role="c", title_cls="s-key")
    f.text(20, 256, "答應的時候就把「還能答應的」扣掉；兌現時兩邊一起少，差不變。所以兌現不會失敗。", "s-sm")
    return figure(f, "兩個計數器，一條規則：答應了還沒配的，永遠不超過空的。")


def f_fault():
    f = Fig("f-fault", 330, "#PF 的分流。頁存在、是寫入、標了 COW：複製那一頁。頁不存在、來自 ring 3：查 VMA，在裡面就配一頁清 0。兩種都回去重做同一條指令；其他的才是程式的錯，結束它")
    f.labeled(20, 130, 150, 56, "#PF", sub="CR2 = 哪個位址", role="bios", title_cls="s-key")
    f.line(170, 158, 208, 158)
    f.labeled(210, 122, 170, 72, "看 error code", sub="在不在、讀或寫、誰", role="c")
    f.path("M380,140 L420,140 L420,58 L458,58")
    f.labeled(460, 30, 200, 56, "存在、寫、COW", sub="Step 26：cow_break", role="c")
    f.line(380, 158, 458, 158)
    f.labeled(460, 130, 200, 56, "不存在、ring 3", sub="這一章：vm_fault", role="c")
    f.path("M380,176 L420,176 L420,258 L458,258")
    f.labeled(460, 230, 200, 56, "其他", sub="寫 text、碰 kernel 的頁", role="bios")
    f.labeled(720, 80, 160, 56, "回去重做", sub="同一條指令", role="dev")
    f.line(660, 58, 718, 98)
    f.line(660, 150, 718, 118)
    f.text(676, 152, "在 VMA 裡", "s-sm")
    f.labeled(720, 230, 160, 56, "結束這個行程", sub="結束碼 -1", role="bios")
    f.line(660, 258, 718, 258)
    f.path("M560,186 L560,208 L790,208 L790,228")
    f.text(576, 204, "不在：野指標", "s-sm")
    f.text(20, 316, "程式從頭到尾不知道自己停過：指令重做一次，這次就成功了。", "s-sm")
    return figure(f, "同一個例外，三種意思；只有一種是錯。")


def f_order():
    f = Fig("f-order", 240, "先查再配和先配再查。先查：break 之後的位址不在任何一段，結束。先配：每一個使用者區的位址都合法，野指標讀到 0，無底的遞迴一路往下寫穿 heap")
    lane(f, 12, 92, "先查 VMA")
    lane(f, 118, 92, "不查，都配")
    f.labeled(210, 34, 200, 52, "讀 break 之後", sub="*(top + 5 頁)")
    f.line(410, 60, 468, 60)
    f.labeled(470, 34, 400, 52, "不在任何一段：結束碼 -1", role="dev")
    f.labeled(210, 140, 200, 52, "讀 break 之後", sub="*(top + 5 頁)")
    f.line(410, 166, 468, 166)
    f.labeled(470, 140, 400, 52, "配一頁給它：讀到 0，結束碼 0", role="bios")
    f.text(20, 232, "bug 沒有不見，只是從「當場被抓到」變成「很久以後答案是錯的」。", "s-sm")
    return figure(f, "查的那一步不是手續，它就是記憶體保護。")


def f_map():
    f = Fig("f-map", 340, "使用者區的第一個 4 MB，由低到高：text、data、heap、空隙 64 KB、堆疊最多 64 KB。heap 往上長、堆疊往下長，中間的空隙不屬於任何人")
    y, h = 60, 70
    parts = ((20, 90, "text", "唯讀", "dev"), (114, 80, "data", "可寫", "dev"), (198, 330, "heap", "sbrk 往上推終點", "asm"),
             (532, 120, "沒答應過", "", None), (656, 90, "空隙", "64 KB", "bios"), (750, 130, "堆疊", "最多 64 KB", "asm"))
    for x, w, a, b, r in parts:
        f.labeled(x, y, w, h, a, sub=b or None, role=r, dashed=r in (None, "bios"))
    f.line(300, 146, 420, 146)
    f.text(300, 166, "長這邊", "s-sm")
    f.line(870, 146, 790, 146)
    f.text(790, 166, "長這邊", "s-sm")
    f.text(20, 48, "0x40000000", "s-mono")
    f.text(628, 48, "0x403e0000", "s-mono")
    f.text(700, 32, "0x403f0000", "s-mono")
    f.text(790, 48, "0x40400000", "s-mono")
    f.text(20, 206, "載入時就配好的：text、data，和堆疊最上面一頁（argv 在那裡）。其他的頁都等第一次碰到。", "s-sm")
    f.text(20, 230, "每一段是 VMA 表的一格：起點、終點、可不可以寫。heap 的終點就是 break，所以不用另外記。", "s-sm")
    f.labeled(20, 252, 270, 60, "落在某一段裡", sub="配一頁，繼續", role="dev")
    f.labeled(316, 252, 270, 60, "落在兩段之間", sub="結束這個行程", role="bios")
    f.labeled(612, 252, 268, 60, "寫唯讀的那一段", sub="結束這個行程", role="bios")
    return figure(f, "一個行程的位址空間，畫成一張表就是這幾格。")


def f_who():
    f = Fig("f-who", 320, "兩條路都會碰到還沒有頁框的頁。程式自己碰：ring 3 的 #PF，vm_fault 配一頁。kernel 替它碰：read 之前先檢查，檢查時就配好，之後複製才不會在 ring 0 出 #PF")
    lane(f, 12, 100, "程式自己碰")
    lane(f, 126, 100, "kernel 替它碰")
    f.labeled(170, 40, 150, 52, "p[0] = 'x'", sub="ring 3")
    f.line(320, 66, 368, 66)
    f.labeled(370, 40, 130, 52, "#PF", role="bios", title_cls="s-key")
    f.line(500, 66, 548, 66)
    f.labeled(550, 40, 130, 52, "vm_fault", role="c", title_cls="s-key")
    f.line(680, 66, 728, 66)
    f.labeled(730, 40, 140, 52, "重做那條指令", role="dev")
    f.labeled(170, 154, 150, 52, "read(fd, p, 10)", sub="ring 3")
    f.line(320, 180, 368, 180)
    f.labeled(370, 154, 130, 52, "user_range_ok", sub="先檢查", role="c", title_cls="s-lbl")
    f.line(500, 180, 548, 180)
    f.labeled(550, 154, 130, 52, "vm_fault", role="c", title_cls="s-key")
    f.line(680, 180, 728, 180)
    f.labeled(730, 154, 140, 52, "才開始複製", role="dev")
    f.text(20, 254, "為什麼不讓 kernel 也走 #PF 那條路：ring 0 碰到不存在的頁，多半是 kernel 自己的 bug，要停下來讓人看到。", "s-sm")
    f.text(20, 276, "先檢查再碰，兩種就分得開：檢查過了還出 #PF，一定是 bug。", "s-sm")
    f.text(20, 304, "COW 也是這兩個地方要處理（Step 26）。每加一種「不是錯的 #PF」，都要記得有兩扇門。", "s-sm")
    return figure(f, "少改一扇門，剛 sbrk 來的緩衝區第一次 read 就會拿到 -14。")


def f_gap():
    f = Fig("f-gap", 330, "9000 bytes 的陣列。以前堆疊一頁、下面空一頁：陣列最低的 byte 跳過空頁，寫進 heap 的最後一頁，沒有人發現。現在堆疊可以長，下面空 64 KB：陣列整個在堆疊裡")
    lane(f, 12, 124, "以前：堆疊一頁，空一頁")
    lane(f, 150, 124, "現在：最多 64 KB，空 64 KB")
    f.labeled(200, 50, 220, 50, "heap", role="dev")
    f.labeled(424, 50, 130, 50, "空一頁", role="bios", dashed=True)
    f.labeled(558, 50, 130, 50, "堆疊一頁", role="dev")
    f.raw('<rect x="376" y="108" width="300" height="12" rx="3" fill="var(--amber)" fill-opacity="0.75"/>')
    f.text(690, 118, "char a[9000]", "s-mono")
    f.text(200, 126, "a[0] 寫在 heap 裡", "s-sm")
    f.line(312, 116, 372, 114)
    f.labeled(200, 188, 130, 50, "heap", role="dev")
    f.labeled(334, 188, 220, 50, "空 64 KB", role="bios", dashed=True)
    f.labeled(558, 188, 320, 50, "堆疊，用到才配", role="asm")
    f.raw('<rect x="596" y="246" width="276" height="12" rx="3" fill="var(--amber)" fill-opacity="0.75"/>')
    f.text(480, 257, "char a[9000]", "s-mono")
    f.text(20, 300, "堆疊不是一格一格往下走的：函式一進來 esp 就減 9000，中間那一頁根本沒有碰到。", "s-sm")
    f.text(20, 320, "空隙要比「一次會跳多遠」大才有用。一次跳超過 128 KB 還是跳得過去。", "s-sm")
    return figure(f, "空隙是拿來被踩到的；太窄，一步就跨過去了。")


def f_grow():
    f = Fig("f-grow", 250, "堆疊一頁一頁長。開始時只有最上面一頁有頁框，每往下跨進新的一頁就 #PF 一次、配一頁；到第 16 頁之後再往下就是空隙，行程被結束")
    for k, (n, title) in enumerate(((1, "剛開始"), (11, "遞迴 40 層"), (16, "沒有終點"))):
        y = 26 + k * 62
        f.text(20, y + 24, title, "s-lbl")
        roles = ["bios"] * 2 + ["asm"] * (16 - n) + ["dev"] * n
        cells(f, 150, y, roles, w=34, h=36)
    f.text(20, 226, "低位址在左邊。橘色是空隙：沒有終點的遞迴把 16 頁用完，下一次就踩到它，只有這個行程結束。", "s-sm")
    return figure(f, "堆疊用多深才配多深，最深 64 KB。")


def f_twomachines():
    f = Fig("f-over", 290, "8 MB 的機器，兩個行程各要 3.5 MB。不多答應：第二個的 sbrk 就回 -12，程式知道、可以處理。隨便答應：第二個的 sbrk 說好，寫到一半被結束")
    lane(f, 12, 110, "不多答應")
    lane(f, 136, 110, "隨便答應")
    for y, a, ar, b, br in ((40, "sbrk 回 -12", "asm", "自己決定怎麼辦", "dev"), (164, "sbrk 說 ok", "asm", "寫到一半：被結束", "bios")):
        f.labeled(150, y, 200, 56, "行程 1", sub="拿走 3.5 MB，寫滿", role="dev")
        f.line(350, y + 28, 398, y + 28)
        f.labeled(400, y, 200, 56, "行程 2", sub=a, role=ar)
        f.line(600, y + 28, 648, y + 28)
        f.labeled(650, y, 220, 56, b, role=br)
    f.text(20, 278, "Linux 預設是下面那一種：大部分的程式要得多、用得少，賭它們不會一起用滿。賭輸時挑一個行程結束。", "s-sm")
    return figure(f, "壞消息早一點說，還是晚一點說。")


def f_fork():
    f = Fig("f-fork", 300, "fork 要再答應一份。父子共用 100 個可寫的頁框，看起來沒有多用；但是兩邊都寫的話要再 100 個。fork 的時候就把這 100 個答應下來；子行程沒寫就結束，承諾還回去")
    f.labeled(20, 40, 180, 60, "父行程", sub="100 頁，都寫過")
    f.labeled(360, 40, 180, 60, "100 個頁框", role="dev", title_cls="s-key")
    f.labeled(700, 40, 180, 60, "子行程", sub="100 頁，全部共用")
    f.line(200, 70, 358, 70)
    f.line(700, 70, 542, 70)
    f.labeled(360, 124, 180, 50, "再答應 100 頁", role="asm")
    f.line(450, 100, 450, 122, dashed=True)
    for x, a, b, r in ((20, "誰先寫一頁", "兌現一頁：答應 －1", "asm"), (316, "子行程先結束", "一頁都沒還回來：答應 －100", "c"), (612, "父行程先結束", "一樣：答應 －100", "c")):
        f.labeled(x, 200, 268, 56, a, sub=b, role=r)
    f.text(20, 286, "先結束的那個沒有真的還出頁框（另一邊還在用），還出來的是「複製的可能」。", "s-sm")
    return figure(f, "共用不等於不用付：先記帳，沒用到再退。")


def f_last():
    f = Fig("f-last", 260, "剩最後 37 個空頁框。32 個留給 page table，5 個答應給行程。kernel 自己一直拿，拿到 32 個就停；那 5 頁照樣寫得進去，最後剩 0 個")
    f.text(20, 30, "37 個空頁框", "s-head")
    cells(f, 20, 42, ["c"] * 32, w=20, h=30)
    cells(f, 788, 42, ["asm"] * 5, w=16, h=30)
    f.text(20, 94, "32 個：kernel 用（page directory、page table、heap）", "s-sm")
    f.text(700, 94, "5 個：答應過的", "s-sm")
    f.labeled(20, 118, 270, 60, "再要 10 頁", sub="5 個不夠：-12", role="bios")
    f.labeled(316, 118, 270, 60, "fork", sub="要再答應一份：-12", role="bios")
    f.labeled(612, 118, 268, 60, "kernel 自己一直拿", sub="第 33 次拿不到", role="c")
    f.text(20, 214, "第三格容易忘。kernel 的 heap、page table 和使用者的頁是同一個池子裡來的，", "s-sm")
    f.text(20, 236, "答應給別人的，kernel 自己也不能拿走，不然承諾就只在「剛好沒有人搶」的時候有效。", "s-sm")
    return figure(f, "承諾要對所有人有效，包括做出承諾的那一個。")


def f_owner():
    f = Fig("f-owner", 270, "行程結束的順序。task_exit 變成 zombie；父行程 wait 收走結束碼；schedule 的 reap 回收 PCB 與 kernel 堆疊；最後 vm_destroy 拆位址空間、照 VMA 表算沒用到的承諾。VMA 表放在 PCB 裡的話，那時已經不見了")
    xs = (20, 240, 460, 680)
    for x, a, b, r in zip(xs, ("task_exit", "wait", "reap", "vm_destroy"), ("變成 zombie", "收走結束碼", "還掉 PCB 與堆疊", "還頁框與承諾"), (None, None, "c", "c")):
        f.labeled(x, 40, 190, 60, a, sub=b, role=r, title_cls="s-key")
    for x in xs[:3]:
        f.line(x + 190, 70, x + 218, 70)
    f.labeled(20, 140, 630, 40, "PCB", role="c")
    f.labeled(20, 192, 850, 40, "位址空間：VMA 表＋page table", role="asm")
    f.text(664, 165, "這時已經沒有了", "s-sm")
    f.text(20, 260, "橫條是各自活到什麼時候。拆的時候還要查 VMA 表，所以它不能跟著 PCB 走。", "s-sm")
    return figure(f, "活得比較久的東西，要自己有一個家。")


def f_disk():
    f = Fig("f-disk", 230, "硬碟的佈局。kernel 的位置從 192 個磁區變成 256 個，後面的檔案系統與測試磁區整個往後移 64")
    for y, name, k, fs, end in ((34, "Step 33", 192, 193, 449), (110, "這一章", 256, 257, 513)):
        f.text(20, y + 28, name, "s-lbl")
        w = 230 * k / 192
        f.labeled(110, y, 34, 46, "1", role="bios")
        f.labeled(148, y, w, 46, f"kernel：{k} 個磁區", role="c")
        f.labeled(148 + w + 4, y, 306, 46, "檔案系統：256 個磁區", role="dev")
        f.labeled(148 + w + 314, y, 34, 46, "1", role="asm")
        f.text(148 + w + 4, y - 6, f"LBA {fs}", "s-mono")
        f.text(148 + w + 306, y - 6, f"LBA {end}", "s-mono")
    f.text(20, 190, "三個數字只寫在 layout.h 一個地方，boot.S、Makefile、kernel 都從那裡拿。", "s-sm")
    f.text(20, 212, "改一行 192 → 256，其他的自己跟著動；測試裡寫死的 LBA 是故意的，要有人發現它變了。", "s-sm")
    return figure(f, "位置算出來，不要抄三份。")


FIGS = [f_two, f_count, f_fault, f_order, f_map, f_who, f_grow, f_gap, f_twomachines, f_fork, f_last, f_owner, f_disk]

if __name__ == "__main__":
    figs = {}
    for fn in FIGS:
        h = fn()
        figs[h.split('id="')[1].split('"')[0]] = h
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
