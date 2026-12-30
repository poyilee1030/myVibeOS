#!/usr/bin/env python3
"""寫作用：產生 Step 39 章裡的機制圖，寫進 docs/_build/src/step39.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step39.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step39.py f-half     # 只印一張

這一章的顏色：紫（c）= 日誌，藍綠（asm）= 真正的位置，綠（dev）= 對的結果，橘（bios）= 出錯、斷電；沒有顏色 = 記憶體裡的；虛線 = 還沒寫進去、不算數。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step39.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_half():
    f = Fig("f-half", 250, "mkdir 要改四個磁區：新目錄、第一份 FAT、第二份 FAT、上一層的目錄項。每一個空隙都可能斷電：寫了兩個就斷，兩份 FAT 不一樣")
    f.text(20, 30, "mkdir /crash 要改的四個磁區", "s-head")
    for i, (t, s) in enumerate((("新目錄的 cluster", ". 與 .."), ("第 1 份 FAT", "cluster 6 有人用"), ("第 2 份 FAT", "一樣的內容"), ("根目錄", "CRASH → 6"))):
        x = 30 + 215 * i
        f.labeled(x, 50, 180, 56, t, sub=s, role="asm" if i < 2 else None, dashed=i >= 2)
        if i:
            f.line(x - 35, 78, x - 2, 78)
    f.line(446, 40, 446, 130, arrow=False, dashed=True)
    f.text(446, 148, "在這裡斷電", "s-lbl", anchor="middle")
    f.labeled(30, 166, 395, 40, "左邊的已經寫進去：兩份 FAT 不一樣", role="bios")
    f.labeled(460, 166, 395, 40, "右邊的沒有：沒有人指到 cluster 6", role="bios")
    f.text(20, 236, "每一次寫入本身沒有問題。問題是這四個要嘛一起有、要嘛一起沒有，硬碟卻只能一次答應一個。", "s-sm")
    return figure(f, "不管怎麼排順序，中間都有三個空隙。")


def f_wal():
    f = Fig("f-wal", 300, "日誌的三步。第一步把標記與四個磁區的內容寫到日誌，flush。第二步寫到真正的位置，flush。第三步把標記清成 0")
    for y, n, t, s in ((20, "①", "寫日誌", "標記 + 4 個磁區的內容，flush"), (110, "②", "寫真正的位置", "4 個磁區，flush"), (200, "③", "清標記", "一個磁區，不用 flush")):
        lane(f, y, 78, f"{n} {t}")
        f.text(20, y + 46, s, "s-sm")
    f.labeled(270, 34, 90, 48, "標記", sub="n = 4", role="c")
    for i, t in enumerate(("新目錄", "FAT 1", "FAT 2", "根目錄")):
        f.labeled(370 + 125 * i, 34, 115, 48, t, sub="完整的內容", role="c")
        f.labeled(370 + 125 * i, 124, 115, 48, t, role="asm")
    f.labeled(270, 214, 90, 48, "標記", sub="0", role="c", dashed=True)
    f.text(20, 292, "分界在 ① 的 flush：它回來之前斷電，等於沒做過；回來之後斷電，開機時照日誌再做一次。", "s-sm")
    return figure(f, "先寫「我打算做什麼」，再真的去做。")


def f_layout():
    f = Fig("f-layout", 270, "檔案系統開頭的保留區。磁區 0 是 boot sector，1 是標記，2 到 16 是內容，17 起是 FAT。標記裡有 magic、檢查和、幾個磁區、每一個要寫到哪裡")
    f.labeled(20, 40, 110, 50, "boot sector", sub="磁區 0")
    f.labeled(136, 40, 90, 50, "標記", sub="1", role="c")
    f.labeled(232, 40, 270, 50, "內容，最多 15 個磁區", sub="2–16", role="c")
    f.labeled(508, 40, 120, 50, "FAT × 2", sub="17–20", role="asm")
    f.labeled(634, 40, 110, 50, "根目錄", sub="21–24", role="asm")
    f.labeled(750, 40, 130, 50, "資料區", sub="25 起", role="asm")
    f.text(20, 28, "BPB 說「保留 17 個磁區」：不認得日誌的工具，會從 17 開始讀", "s-sm")
    f.path("M181,90 L181,130")
    xs = ((40, 150, "magic", "VLOG，0 = 沒有"), (200, 170, "檢查和", "標記與內容一起算"), (380, 110, "n", "幾個磁區"), (500, 360, "lba[15]", "第 i 個內容要寫到哪個磁區"))
    for x, w, t, s in xs:
        f.labeled(x, 134, w, 50, t, sub=s, role="c")
    f.text(20, 220, "一批最多幾個：寫檔是資料 2、FAT 4、目錄項 1，一共 7 個。mkdir 最多也是 7 個以內，15 個很夠。", "s-sm")
    f.text(20, 244, "放不下就整批不算，不會只寫一部分。", "s-sm")
    return figure(f, "日誌藏在 FAT 規格本來就留好的地方。")


def f_when():
    f = Fig("f-when", 280, "在不同時候斷電，開機之後看到什麼。日誌寫到一半：檢查和不對，當作沒有，是舊的。日誌寫完：重做，是新的。真正的位置寫到一半：重做，是新的。標記清掉之後：什麼都不用做，是新的")
    rows = (("日誌寫到一半", "檢查和不對", "當作沒有這一批", "舊的"),
            ("日誌寫完、flush 了", "檢查和對", "照著再寫 4 個磁區", "新的"),
            ("真正的位置寫到一半", "檢查和對", "照著再寫 4 個磁區", "新的"),
            ("標記清掉了", "標記是 0", "什麼都不用做", "新的"))
    for x, t in ((20, "斷電的時候"), (270, "開機時看到"), (470, "所以"), (720, "結果")):
        f.text(x, 28, t, "s-head")
    for i, (a, b, c, d) in enumerate(rows):
        y = 42 + 48 * i
        f.labeled(20, y, 230, 38, a, role="bios")
        f.labeled(270, y, 180, 38, b, role="c")
        f.labeled(470, y, 230, 38, c, role="asm" if "再寫" in c else None)
        f.labeled(720, y, 150, 38, d, role="dev")
    f.text(20, 262, "沒有第三種結果。「一半」只會出現在硬碟上，不會出現在開機之後看到的檔案系統裡。", "s-sm")
    return figure(f, "開機的時候只要看標記，就知道該往前還是往後。")


def f_cache():
    f = Fig("f-cache", 270, "硬碟有自己的快取。kernel 依序送出日誌和真正的位置，硬碟回報完成，但是都還在快取裡，寫進磁片的順序由它決定。斷電時可能真正的位置已經寫了，日誌還沒有")
    f.text(20, 30, "拿掉 ① 的 flush", "s-head")
    for i, (t, r) in enumerate((("日誌", "c"), ("新目錄", "asm"), ("FAT 1", "asm"), ("FAT 2", "asm"))):
        f.labeled(20 + 130 * i, 50, 118, 40, t, role=r)
    f.text(560, 75, "kernel 送出的順序", "s-sm")
    for i in range(4):
        f.line(79 + 130 * i, 90, 79 + 130 * i, 118)
    f.labeled(20, 120, 508, 40, "硬碟的快取：「收到了」，還沒寫進磁片")
    f.text(560, 145, "斷電就沒了", "s-sm")
    f.line(469, 160, 469, 188)
    for i, t in enumerate(("日誌", "新目錄", "FAT 1", "FAT 2")):
        f.labeled(20 + 130 * i, 190, 118, 40, t, role="asm" if i == 3 else None, dashed=i != 3)
    f.text(560, 215, "真的寫進去的：只有最後一個", "s-sm")
    f.text(20, 260, "FAT 2 是新的，其他都是舊的，日誌裡也沒有東西可以重做。所以日誌一定要先 flush，才能碰真正的位置。", "s-sm")
    return figure(f, "「寫完了」不等於「寫進去了」；flush 是唯一能說順序的方法。")


def f_sum():
    f = Fig("f-sum", 250, "標記先寫進去了，內容還沒寫完。檢查和從標記的 n 算到最後一個內容。內容是上一批留下來的，算出來不一樣，就當作沒有這一批")
    f.text(20, 30, "寫日誌寫到一半", "s-head")
    f.labeled(20, 46, 170, 54, "標記（新的）", sub="n = 4，和 = A", role="c")
    for i, (t, new) in enumerate((("新的內容", 1), ("新的內容", 1), ("上一批的", 0), ("上一批的", 0))):
        f.labeled(200 + 130 * i, 46, 120, 54, t, role="c" if new else "bios", dashed=not new)
    f.path("M720,73 L760,73 L760,130 L450,130 L450,150")
    f.labeled(300, 152, 300, 40, "重新算一遍：和 = B，不一樣", role="bios")
    f.line(600, 172, 648, 172)
    f.labeled(650, 152, 220, 40, "不算數，當作沒有", role="dev")
    f.text(20, 226, "只算標記自己的檢查和不夠：標記是完整的，壞的是後面的內容。所以要連內容一起算。", "s-sm")
    return figure(f, "檢查和讓「寫到一半」自己露出來，標記和內容就可以一起送。")


def f_redo():
    f = Fig("f-redo", 230, "重做就是把同樣的內容再寫一次。第一次重做到第二個磁區斷電，下次開機標記還在，從頭再寫一遍，結果一樣")
    for y, name, k in ((20, "第一次開機", 2), (100, "第二次開機", 4)):
        lane(f, y, 70, name)
        for i in range(4):
            f.labeled(150 + 120 * i, y + 16, 108, 38, ("新目錄", "FAT 1", "FAT 2", "根目錄")[i], role="asm" if i < k else None, dashed=i >= k)
        if k == 2:
            f.labeled(650, y + 16, 210, 38, "又斷電：標記還在", role="bios")
        else:
            f.labeled(650, y + 16, 210, 38, "寫完，flush，清標記", role="dev")
    f.text(20, 196, "日誌裡寫的是「這個磁區變成這樣」，不是「加 1」。寫一次和寫三次的結果一樣，所以不用記做到哪裡。", "s-sm")
    f.text(20, 218, "如果記的是「大小加 512」，重做兩次就多 512。", "s-sm")
    return figure(f, "重做可以重來：這叫冪等（idempotent）。")


def f_batch():
    f = Fig("f-batch", 260, "一個動作包成一批。begin 開始；中間改的都只在記憶體的 batch 與 FAT；成功就 commit 寫進硬碟；失敗就把 batch 丟掉、FAT 從上一批做完時的複本拿回來")
    f.labeled(20, 90, 110, 46, "begin")
    f.line(130, 113, 168, 113)
    f.labeled(170, 60, 250, 46, "batch：要寫的磁區", sub="同一個寫兩次，算後面的", role="c")
    f.labeled(170, 120, 250, 46, "記憶體裡的 FAT", sub="配 cluster、接鏈", role="c")
    f.path("M420,83 L470,83 L470,60 L518,60")
    f.path("M420,143 L470,143 L470,166 L518,166")
    f.text(490, 48, "成功", "s-sm", anchor="middle")
    f.text(490, 186, "失敗", "s-sm", anchor="middle")
    f.labeled(520, 34, 350, 50, "commit：①②③", sub="FAT 的複本也更新", role="dev")
    f.labeled(520, 140, 350, 50, "全部不算", sub="丟掉 batch，FAT 從複本拿回來", role="bios")
    f.text(20, 222, "以前 mkdir 做到一半失敗，要記得把配到的 cluster 還回去，漏一個地方就漏掉空間。", "s-sm")
    f.text(20, 244, "現在不用：做到哪裡失敗都一樣，回到上一批做完的樣子。硬碟上什麼都還沒寫。", "s-sm")
    return figure(f, "日誌本來是為了斷電，順便讓「失敗」也變簡單了。")


def f_error():
    f = Fig("f-error", 270, "硬碟回報失敗的三種情況。寫日誌失敗：清掉標記，動作失敗，什麼都沒變。寫真正的位置失敗：動作算成功，內容留在記憶體裡，下一批之前再寫。連標記都清不掉：從此不准寫")
    rows = (("① 寫日誌失敗", "清掉標記", "動作回 -5，什麼都沒變", "dev"),
            ("② 真正的位置寫失敗", "留著 batch，下一批之前再寫一次", "動作成功：日誌裡已經有了", "dev"),
            ("① 失敗，標記也清不掉", "不知道下次開機會不會重做", "從此不准寫，只能讀", "bios"))
    for x, t in ((20, "硬碟說失敗"), (270, "怎麼辦"), (600, "程式看到")):
        f.text(x, 28, t, "s-head")
    for i, (a, b, c, r) in enumerate(rows):
        y = 42 + 56 * i
        f.labeled(20, y, 230, 44, a, role="bios")
        f.line(250, y + 22, 268, y + 22)
        f.labeled(270, y, 310, 44, b)
        f.line(580, y + 22, 598, y + 22)
        f.labeled(600, y, 270, 44, c, role=r)
    f.text(20, 236, "「失敗」可能是沒寫，也可能是寫了、只是沒有回報。第一種和第三種都要當成「說不定寫了」。", "s-sm")
    f.text(20, 258, "已經說失敗的動作，如果下次開機被重做，程式會看到一個它以為不存在的目錄。", "s-sm")
    return figure(f, "分界一樣是 ① 的 flush：之前算失敗，之後算成功。")


def f_test():
    f = Fig("f-test", 300, "斷電測試的流程。先跑一次，把每一次寫入與 flush 錄下來；在主機上做出停在每一步的硬碟；每一種都開機重做；再檢查檔案系統與內容")
    for i, (t, s, r) in enumerate((("① 錄", "QEMU 記下每次寫入", None), ("② 切", "停在第 k 步的硬碟", "bios"), ("③ 開機", "真的 kernel 重做", "c"), ("④ 檢查", "fsck.py 與內容", "dev"))):
        f.labeled(20 + 220 * i, 30, 190, 56, t, sub=s, role=r)
        if i:
            f.line(-10 + 220 * i, 58, 18 + 220 * i, 58)
    f.text(20, 124, "同一步要切好幾種，因為 flush 之後的寫入，哪幾個真的在磁片上不一定：", "s-lbl")
    names = ("全部寫進去", "都沒有", "只有最後一次", "只有第一次的沒有")
    for i, n in enumerate(names):
        x = 20 + 220 * i
        f.text(x, 152, n, "s-sm")
        land = ((1, 1, 1), (0, 0, 0), (0, 0, 1), (0, 1, 1))[i]
        f.box(x, 162, 44, 34, role="asm")
        for k in range(3):
            f.box(x + 50 + 46 * k, 162, 40, 34, role="asm" if land[k] else None, dashed=not land[k])
        f.line(x + 47, 158, x + 47, 200, arrow=False)
    f.text(20, 226, "直線是最後一次 flush：左邊的一定在，右邊的不一定。", "s-sm")
    f.text(20, 256, "內容要剛好是這一批之前或之後的樣子。日誌 flush 過了，就只准是之後的。", "s-sm")
    f.text(20, 278, "直接殺掉 QEMU 測不出漏掉的 flush：寫過的都在主機的快取裡，一個都不會少。", "s-sm")
    return figure(f, "錄一次，就可以在每一個地方斷電。")


FIGS = [f_half, f_test, f_wal, f_when, f_layout, f_cache, f_sum, f_redo, f_batch, f_error]
if __name__ == "__main__":
    figs = {}
    for fn in FIGS:
        h = fn()
        figs[h.split('id="')[1].split('"')[0]] = h
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
