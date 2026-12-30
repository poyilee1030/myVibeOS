#!/usr/bin/env python3
"""寫作用：產生 Step 35 章裡的機制圖，寫進 docs/_build/src/step35.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step35.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step35.py f-path     # 只印一張

這一章的顏色：紫（c）= kernel，藍綠（asm）= 檔案的內容、硬碟，綠（dev）= 有頁框的頁，橘（bios）= 出錯、衝突；沒有顏色 = ring 3 的程式；虛線 = 還沒有頁框。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step35.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def cells(f, x, y, roles, w=34, h=34):
    for i, r in enumerate(roles):
        f.box(x + i * (w + 4), y, w, h, role=r, rx=4, dashed=r is None)


def f_path():
    f = Fig("f-path", 290, "用 read 與用 mmap 讀同一個檔案。read：程式先準備緩衝區，system call 把整段抄過來。mmap：先說好這段位址是那個檔案，碰到哪一頁，#PF 才讀哪一頁")
    lane(f, 12, 110, "read：現在抄給我")
    lane(f, 136, 110, "mmap：這段位址就是它")
    f.labeled(200, 42, 180, 56, "read(fd, buf, 9000)", sub="一次 system call")
    f.line(380, 70, 418, 70)
    f.labeled(420, 42, 200, 56, "讀 18 個磁區", sub="整段，用不用得到都讀", role="asm")
    f.line(620, 70, 658, 70)
    f.labeled(660, 42, 210, 56, "抄進 buf", role="c")
    f.labeled(200, 166, 180, 56, "mmap(fd, 9000, 0)", sub="登記一格，不讀")
    f.line(380, 194, 418, 194)
    f.labeled(420, 166, 200, 56, "x = p[5000]", sub="碰到第二頁：#PF")
    f.line(620, 194, 658, 194)
    f.labeled(660, 166, 210, 56, "讀 8 個磁區", sub="只有那一頁", role="asm")
    f.text(20, 274, "之後再碰同一頁，就是普通的記憶體，kernel 完全不知道。", "s-sm")
    return figure(f, "一個是搬資料，一個是約定；約定好了，用到才搬。")


def f_page():
    f = Fig("f-page", 300, "一頁裡只有一段是檔案的。text 的最後一頁：前面是檔案，後面是 0。data 與 bss 同一頁：data 從檔案來，bss 是 0。完全落在檔案範圍之外的頁整頁是 0，不讀硬碟")
    rows = ((40, "檔案的最後一頁", (("檔案的 808 bytes", 220, "asm"), ("0", 420, None))),
            (116, ".data 接著 .bss", ((".data：檔案", 150, "asm"), (".bss：0", 490, None))),
            (192, "整頁都在檔尾之後", (("0：不用讀硬碟", 644, None),)))
    for y, name, parts in rows:
        f.text(20, y + 28, name, "s-lbl")
        x = 220
        for t, w, r in parts:
            f.labeled(x, y, w, 46, t, role=r, dashed=r is None)
            x += w + 4
    f.text(220, 30, "一頁 4096 bytes", "s-sm")
    f.text(20, 270, "[lo, hi) = 這一頁和 [data, data_end) 重疊的部分。先整頁清 0，再把重疊的讀進來，三種情況用同一段程式。", "s-sm")
    return figure(f, "先清 0，再蓋上檔案的部分；順序反過來會把 .data 清掉。")


def f_source():
    f = Fig("f-source", 300, "vm_fault 的三種來源。查 VMA：沒有檔案，或這一頁在檔案範圍之外，給一頁 0；在檔案範圍裡，先讀進 load_buf 再填進新的頁框；共用的頁登記時就配好，不會再走到這裡")
    f.labeled(20, 110, 150, 60, "#PF", sub="或 kernel 替它碰", role="bios", title_cls="s-key")
    f.line(170, 140, 208, 140)
    f.labeled(210, 104, 170, 72, "查 VMA", sub="是你的嗎？內容從哪來？", role="c")
    f.path("M380,126 L420,126 L420,56 L458,56")
    f.line(380, 140, 458, 140)
    f.path("M380,156 L420,156 L420,226 L458,226")
    f.labeled(460, 28, 190, 56, "沒有檔案", sub="heap、堆疊、.bss", role="c")
    f.labeled(460, 112, 190, 56, "檔案的一段", sub="讀進 load_buf", role="asm")
    f.labeled(460, 198, 190, 56, "不是你的", sub="或寫了唯讀的", role="bios")
    f.line(650, 56, 698, 56)
    f.line(650, 140, 698, 140)
    f.line(650, 226, 698, 226)
    f.labeled(700, 28, 180, 56, "新的一頁：0", role="dev")
    f.labeled(700, 112, 180, 56, "新的一頁：檔案", role="dev")
    f.labeled(700, 198, 180, 56, "結束這個行程", role="bios")
    f.text(20, 288, "上一章只有第一條和第三條。COW 不在這裡：那時頁是在的，只是不能寫。", "s-sm")
    return figure(f, "同一個例外，多問一句「本來該有什麼」。")


def f_load():
    f = Fig("f-load", 300, "載入 MMAP.ELF。以前：34 個磁區全部讀進來、配好全部的頁，才開始跑。現在：讀標頭、登記兩格 VMA 就開始跑，碰到的頁才讀，表格的兩頁從頭到尾沒有讀")
    lane(f, 12, 100, "以前：整個讀進來")
    lane(f, 126, 100, "現在：登記，跑到才讀")
    f.text(170, 38, "檔案裡的頁", "s-sm")
    cells(f, 170, 46, ["asm"] * 5, w=52, h=40)
    f.text(490, 38, ".bss", "s-sm")
    cells(f, 490, 46, ["dev"] * 9, w=28, h=40)
    f.text(790, 72, "……75 頁", "s-sm")
    f.text(170, 152, "檔案裡的頁", "s-sm")
    cells(f, 170, 160, ["asm", None, None, None, "asm"], w=52, h=40)
    f.text(490, 152, ".bss", "s-sm")
    cells(f, 490, 160, [None] * 9, w=28, h=40)
    f.text(790, 186, "……75 頁", "s-sm")
    f.text(20, 254, "有顏色 = 有頁框。虛線的頁也是答應過的，程式隨時可以碰；只是這一次沒有。", "s-sm")
    f.text(20, 276, "讀進來的也只到 .data 的結尾：符號表不屬於任何一段，從來不會被讀到。", "s-sm")
    return figure(f, "exec 變成幾筆登記；真正的讀取分散到執行的途中。")


def f_late():
    f = Fig("f-late", 310, "共用的頁什麼時候配。碰到才配：fork 時兩邊都沒有頁框，之後各配各的，兩個不同的頁框。登記就配：fork 抄頁表時抄到同一個頁框，兩邊寫的是同一份")
    lane(f, 12, 124, "碰到才配")
    lane(f, 150, 124, "登記就配")
    for y, late in ((40, True), (178, False)):
        f.labeled(150, y, 170, 40, "父行程的頁表")
        f.labeled(150, y + 48, 170, 40, "子行程的頁表")
        f.labeled(420, y + 29, 130, 30, "fork", role="c", title_cls="s-key")
        if late:
            f.labeled(690, y, 180, 40, "頁框 A：0", role="bios")
            f.labeled(690, y + 48, 180, 40, "頁框 B：42", role="bios")
            f.line(320, y + 20, 688, y + 20, dashed=True)
            f.line(320, y + 68, 688, y + 68, dashed=True)
        else:
            f.labeled(690, y + 24, 180, 40, "頁框 A：42", role="dev")
            f.path(f"M320,{y + 12} L640,{y + 12} L688,{y + 36}")
            f.path(f"M320,{y + 76} L640,{y + 76} L688,{y + 52}")
    f.text(20, 298, "fork 抄的是頁表。頁表裡還沒有東西，就抄不到「同一個」。", "s-sm")
    return figure(f, "要共用一樣東西，那樣東西得先存在。")


def f_three():
    f = Fig("f-three", 300, "fork 之後三種頁怎麼辦。匿名私有：標 COW，誰寫誰複製。匿名共用：照樣可寫，兩邊同一個頁框。檔案私有：讀進來的標 COW，還沒讀的各讀各的")
    for t, x in (("哪一種", 20), ("fork 做什麼", 260), ("子行程寫了", 480), ("父行程看得到嗎", 700)):
        f.text(x, 32, t, "s-head")
    rows = (("空的、私有", "標成 COW", "自己多一份", "看不到", None), ("空的、共用", "照抄，還是可寫", "寫在同一個頁框", "看得到", "dev"), ("檔案、私有", "讀進來的標 COW", "自己多一份", "看不到，檔案也不變", None), ("唯讀的 text", "照抄", "被結束", "永遠是同一份", "asm"))
    for i, (a, b, c, d, r) in enumerate(rows):
        y = 46 + i * 54
        f.labeled(20, y, 220, 44, a)
        f.labeled(260, y, 200, 44, b, role="c")
        f.labeled(480, y, 200, 44, c, role="bios" if c == "被結束" else None)
        f.labeled(700, y, 180, 44, d, role=r)
    f.text(20, 282, "還沒有頁框的頁，fork 只抄 VMA 那一格：之後兩邊各自去拿 0 或去讀檔案。", "s-sm")
    return figure(f, "「共用」有兩種：看起來分開的，和真的同一份的。")


def f_dead():
    f = Fig("f-dead", 300, "自己等自己。read 拿著 fat_lock，抄給使用者；那一頁還在硬碟上，要去讀檔案，又要拿 fat_lock。鎖在自己手上，永遠等不到")
    f.labeled(20, 40, 180, 60, "read", sub="拿 fat_lock", role="c", title_cls="s-key")
    f.line(200, 70, 238, 70)
    f.labeled(240, 40, 190, 60, "讀 512 bytes", sub="硬碟 → kernel", role="asm")
    f.line(430, 70, 468, 70)
    f.labeled(470, 40, 190, 60, "抄給使用者", sub="目的地還沒讀進來", role="c")
    f.line(660, 70, 698, 70)
    f.labeled(700, 40, 180, 60, "vm_fault", sub="這一頁在檔案裡", role="c", title_cls="s-key")
    f.path("M790,100 L790,150 L112,150 L112,104")
    f.text(330, 142, "要讀檔案，拿 fat_lock：在自己手上", "s-lbl")
    f.raw('<rect x="20" y="178" width="410" height="12" rx="3" fill="var(--amber)" fill-opacity="0.75"/>')
    f.text(20, 210, "這一段拿著鎖才對：硬碟 → kernel 的緩衝區", "s-sm")
    f.raw('<rect x="470" y="178" width="410" height="12" rx="3" fill="var(--muted)" fill-opacity="0.35"/>')
    f.text(470, 210, "這一段要先放掉", "s-sm")
    f.text(20, 250, "以前沒事，是因為以前程式的每一頁在開始跑之前就全部讀好了。", "s-sm")
    f.text(20, 272, "規則沒有寫在鎖上，只能寫在註解裡：fat.h 說「拿著它的時候不可以碰使用者的記憶體」。", "s-sm")
    return figure(f, "死結不一定要兩個人。")


def f_locks():
    f = Fig("f-locks", 290, "一次 read 1000 bytes 的兩把鎖。pos 從頭到尾拿著；fat_lock 只在每一段讀硬碟的時候拿，抄給使用者的時候放掉，別的行程這時可以讀別的檔案")
    f.text(20, 44, "做什麼", "s-lbl")
    xs = (130, 316, 502, 688)
    for x, t, r in zip(xs, ("讀 512", "抄給使用者", "讀 488", "抄給使用者"), ("asm", "c", "asm", "c")):
        f.labeled(x, 22, 182, 44, t, role=r)
    f.text(20, 110, "pos", "s-key")
    f.labeled(130, 88, 740, 38, "這個 fd 讀到哪裡：別人不能插隊", role="c")
    f.text(20, 164, "fat_lock", "s-key")
    f.labeled(130, 142, 182, 38, "FAT 的緩衝區", role="asm")
    f.labeled(502, 142, 182, 38, "FAT 的緩衝區", role="asm")
    f.text(330, 166, "放掉：會睡的事在這裡", "s-sm")
    f.text(20, 224, "只有 fat_lock 的話，縮短它之後，共用 fd 的兩個行程會讀到同一段、又一起把位移往前推。", "s-sm")
    f.text(20, 246, "只有 pos 的話，兩個行程開不同的檔案，會同時去改 fat.c 那一個共用的緩衝區。", "s-sm")
    f.text(20, 272, "順序固定：pos → load_lock → fat_lock。每個人都照這個順序拿，就不會互相等。", "s-sm")
    return figure(f, "一把鎖順便做兩件事，拆開時兩件都要記得。")


def f_order():
    f = Fig("f-order", 320, "兩個人同時寫 pipe。先算好再抄：A 算出寫在第 0 格，抄到一半睡著；B 看到環是空的，也算出第 0 格，兩份混在一起。先準備好再看：A 先把頁弄進來，之後看環、抄、往前推一口氣做完")
    lane(f, 12, 128, "先看環，再碰使用者的頁")
    lane(f, 152, 128, "先碰使用者的頁，再看環")
    f.text(20, 64, "A", "s-key")
    f.text(20, 112, "B", "s-key")
    f.labeled(50, 42, 170, 38, "寫在第 0 格")
    f.labeled(224, 42, 130, 38, "抄一半：睡", role="bios")
    f.labeled(358, 90, 170, 38, "寫在第 0 格", role="bios")
    f.labeled(532, 90, 130, 38, "抄")
    f.labeled(666, 42, 210, 38, "醒來，接著抄", role="bios")
    f.text(20, 204, "A", "s-key")
    f.text(20, 252, "B", "s-key")
    f.labeled(50, 182, 170, 38, "弄頁進來：睡", role="asm")
    f.labeled(224, 230, 170, 38, "弄頁進來：睡", role="asm")
    f.labeled(398, 182, 230, 38, "第 0 格、抄、往前推", role="dev")
    f.labeled(632, 230, 244, 38, "第 100 格、抄、往前推", role="dev")
    f.text(20, 306, "綠色那一塊裡沒有會睡的事，所以不會被別人切開。要睡的全部排到前面去。", "s-sm")
    return figure(f, "看到的東西，睡一覺起來就不算數了。")


def f_refs():
    f = Fig("f-refs", 310, "開檔物件的參考。fd 一份，父行程的 VMA 一份，fork 之後子行程各再一份。關掉 fd 少一份，檔案還在用；最後一份放掉才真的關，之後才刪得掉")
    f.labeled(330, 110, 240, 70, "開檔物件", sub="記著幾個人在用", role="c", title_cls="s-key")
    f.labeled(20, 30, 200, 50, "父行程的 fd")
    f.labeled(20, 116, 200, 58, "父行程的 VMA", sub="mmap 的，或自己的 text", role="dev")
    f.labeled(680, 30, 200, 50, "子行程的 fd")
    f.labeled(680, 116, 200, 58, "子行程的 VMA", sub="fork 時多拿一份", role="dev")
    f.path("M220,55 L280,55 L328,124")
    f.line(220, 145, 328, 145)
    f.path("M680,55 L620,55 L572,124")
    f.line(680, 145, 572, 145)
    f.labeled(330, 214, 240, 50, "unlink、creat、write", sub="看計數，不是看 fd", role="bios")
    f.line(450, 182, 450, 212)
    f.text(20, 296, "close(fd) 少一份，munmap 少一份，行程結束把剩下的全部放開。最後一份走了，檔案才算沒有人用。", "s-sm")
    return figure(f, "fd 只是拿著檔案的其中一種方法。")


def f_tables():
    f = Fig("f-tables", 290, "256 MB 的機器要一大塊記憶體。資料頁都答應好了，但是 60 幾張 page table 沒有算進去，kernel 只留 32 個頁框：寫到第 33 個 4 MB 時沒有地方放 page table。現在 mmap 當場就把 page table 配好，不夠就說不夠")
    lane(f, 12, 104, "只答應資料頁")
    lane(f, 130, 104, "page table 當場配好")
    f.labeled(190, 40, 190, 56, "mmap 說好", sub="資料頁都算過了", role="dev")
    f.line(380, 68, 418, 68)
    f.labeled(420, 40, 200, 56, "寫了 32 個 4 MB", sub="用掉 32 張 page table")
    f.line(620, 68, 658, 68)
    f.labeled(660, 40, 210, 56, "下一個：沒有頁框", sub="程式被結束", role="bios")
    f.labeled(190, 158, 190, 56, "mmap 先配 64 張", sub="拿不到第 33 張", role="c")
    f.line(380, 186, 418, 186)
    f.labeled(420, 158, 200, 56, "收回，回 -12", role="c")
    f.line(620, 186, 658, 186)
    f.labeled(660, 158, 210, 56, "程式少要一點", sub="或換別的辦法", role="dev")
    f.text(20, 268, "128 MB 的機器剛好差一點點不會出事，所以這個錯在平常的機器上看不到。", "s-sm")
    return figure(f, "承諾要算進全部的成本，不是只算看得到的那一部分。")


FIGS = [f_path, f_page, f_source, f_load, f_late, f_three, f_dead, f_locks, f_order, f_refs, f_tables]

if __name__ == "__main__":
    figs = {}
    for fn in FIGS:
        h = fn()
        figs[h.split('id="')[1].split('"')[0]] = h
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
