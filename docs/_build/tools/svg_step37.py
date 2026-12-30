#!/usr/bin/env python3
"""寫作用：產生 Step 37 章裡的機制圖，寫進 docs/_build/src/step37.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step37.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step37.py f-three    # 只印一張

這一章的顏色：紫（c）= kernel 記憶體裡的東西，藍綠（asm）= 硬碟上的，綠（dev）= 對的結果，橘（bios）= 出錯、被蓋掉；沒有顏色 = ring 3 的程式；虛線 = 空的。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step37.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_three():
    f = Fig("f-three", 310, "三層：fd 是行程表格裡的號碼，指到開檔物件；開檔物件記著位移，指到硬碟上的檔案。fork 之後父子的 fd 指到同一個開檔物件，共用位移；另外 open 一次會有新的開檔物件，位移是自己的")
    for x, t in ((20, "fd：行程的表格"), (330, "開檔物件：位移在這裡"), (680, "檔案：大小在這裡")):
        f.text(x, 32, t, "s-head")
    f.labeled(20, 50, 210, 46, "父行程 fd 3")
    f.labeled(20, 110, 210, 46, "子行程 fd 3")
    f.labeled(20, 190, 210, 46, "別的行程 fd 4")
    f.labeled(330, 72, 220, 60, "位移 700", sub="fork 之後兩個人用", role="c")
    f.labeled(330, 184, 220, 60, "位移 0", sub="另外 open 的", role="c")
    f.labeled(680, 120, 200, 70, "NOTES.TXT", sub="目錄項：大小 1600", role="asm")
    f.line(230, 73, 328, 92)
    f.line(230, 133, 328, 114)
    f.line(230, 213, 328, 213)
    f.path("M550,102 L610,102 L678,140")
    f.path("M550,214 L610,214 L678,170")
    f.text(20, 276, "lseek 只改中間那一層的一個數字：硬碟完全不知道，共用它的人會一起被移動，自己 open 的人不受影響。", "s-sm")
    f.text(20, 298, "檔案變長改的是右邊那一層：每個人都看得到。", "s-sm")
    return figure(f, "位移屬於「這一次打開」，大小屬於「這個檔案」。")


def f_seek():
    f = Fig("f-seek", 250, "lseek 的三種起點。SEEK_SET 從檔頭算，SEEK_CUR 從目前的位移算，SEEK_END 從檔尾算。結果必須在 0 到檔案大小之間")
    f.labeled(60, 80, 780, 44, "NOTES.TXT，1600 bytes", role="asm")
    for x, t, s in ((60, "0", "SEEK_SET"), (450, "800", "SEEK_CUR"), (840, "1600", "SEEK_END")):
        f.line(x, 60, x, 78)
        f.text(x, 52, s, "s-key", anchor="middle")
        f.text(x, 146, t, "s-lbl", anchor="middle")
    f.path("M60,166 L60,178 L401,178 L401,130")
    f.text(230, 196, "lseek(fd, 700, SEEK_SET)", "s-sm", anchor="middle")
    f.path("M840,156 L840,178 L770,178 L770,130")
    f.text(840, 196, "lseek(fd, -13, SEEK_END)，畫得比較遠", "s-sm", anchor="end")
    f.text(20, 232, "超過 1600 回 -22：FAT 沒有辦法記「中間有一段沒寫過」。位移剛好等於 1600 可以，那是下一個要寫的地方。", "s-sm")
    return figure(f, "同一個數字，三種說法；lseek(fd, 0, SEEK_END) 順便問出檔案多長。")


def f_race():
    f = Fig("f-race", 330, "兩個人接同一個檔案。開檔時就記住檔尾：兩個人都從 8 寫起，後寫的蓋掉先寫的。每次寫的時候才看檔尾：第二個人看到的是第一個人寫完之後的檔尾")
    lane(f, 12, 136, "開檔時就記住檔尾")
    lane(f, 162, 136, "寫的時候才看檔尾")
    for y, late in ((44, False), (194, True)):
        f.text(30, y + 26, "A", "s-key")
        f.text(30, y + 76, "B", "s-key")
        if late:
            f.labeled(60, y, 150, 38, "open")
            f.labeled(60, y + 50, 150, 38, "open")
            f.labeled(240, y, 250, 38, "檔尾是 8：寫 8–9", role="dev")
            f.labeled(510, y + 50, 250, 38, "檔尾是 10：寫 10–11", role="dev")
        else:
            f.labeled(60, y, 150, 38, "open：檔尾是 8")
            f.labeled(60, y + 50, 150, 38, "open：檔尾是 8")
            f.labeled(240, y, 250, 38, "寫 8–9", role="dev")
            f.labeled(510, y + 50, 250, 38, "寫 8–9：蓋掉 A 的", role="bios")
    f.text(20, 320, "「先 lseek 到檔尾、再 write」是兩次 system call，中間一樣會插進別人：結果和上面那一種相同。", "s-sm")
    return figure(f, "檔尾是大家的，只有拿著鎖的時候看到的才算數。")


def f_locks():
    f = Fig("f-locks", 300, "一次接 1000 bytes。kernel 一次抄 512，分兩段。只靠 fat_lock：兩段之間會夾進 B 的。append_lock 從頭拿到尾：B 等 A 的兩段都寫完")
    lane(f, 12, 116, "只有 fat_lock")
    lane(f, 142, 116, "外面再一把 append_lock")
    xs = (150, 330, 510, 690)
    for x, (t, r) in zip(xs, (("A：512", "c"), ("B：512", "bios"), ("A：488", "c"), ("B：488", "bios"))):
        f.labeled(x, 46, 172, 40, t, role=r)
    f.text(150, 112, "檔案裡：A 的一半、B 的一半、A 的另一半、B 的另一半", "s-sm")
    for x, (t, r) in zip(xs, (("A：512", "c"), ("A：488", "c"), ("B：512", "dev"), ("B：488", "dev"))):
        f.labeled(x, 176, 172, 40, t, role=r)
    f.text(150, 242, "兩筆都是完整的", "s-sm")
    f.text(20, 286, "不能從頭到尾拿著 fat_lock：抄使用者的記憶體時可能 #PF、去讀檔案，又要拿它（Step 35 的死結）。", "s-sm")
    return figure(f, "鎖住「一件事」，不是鎖住「一段程式」。")


def f_flags():
    f = Fig("f-flags", 300, "三個旗標各管一件事。檔案不存在：有 O_CREATE 就建，沒有就 -2。檔案存在：有 O_TRUNC 就清空，別人開著就 -16；沒有就照原樣打開。O_APPEND 管的是之後的每一次 write")
    f.text(250, 32, "檔案不存在", "s-head", anchor="start")
    f.text(520, 32, "檔案已經有了", "s-head")
    rows = (("0（open）", "-2 沒有這個檔", "打開", "bios", "dev"), ("O_CREATE", "建一個", "打開，內容照舊", "dev", "dev"),
            ("O_CREATE | O_TRUNC（creat、>）", "建一個", "清空；有人開著就 -16", "dev", "asm"), ("O_CREATE | O_APPEND（>>）", "建一個", "打開，之後都寫在檔尾", "dev", "dev"))
    for i, (a, b, c, r1, r2) in enumerate(rows):
        y = 46 + i * 52
        f.text(20, y + 26, a, "s-sm")
        f.labeled(250, y, 250, 42, b, role=r1)
        f.labeled(520, y, 360, 42, c, role=r2)
    f.text(20, 284, "前兩個只管打開的那一刻。O_APPEND 不一樣：它記在開檔物件裡，管到關掉為止。", "s-sm")
    return figure(f, "以前的 O_CREATE 一個人做兩件事，拆開才組得出 >>。")


def f_eio():
    f = Fig("f-eio", 280, "讀不出目錄。把「讀不出來」當成「沒有這個檔」：就去建一個，建檔的程式這次讀得到，發現已經有了，把它清空。分成三種答案：有、沒有、不知道，不知道就回 -5")
    lane(f, 12, 100, "兩種答案")
    lane(f, 126, 100, "三種答案")
    for x, (t, s, r) in zip((130, 330, 530, 720), (("找 NOTES.TXT", "這次讀失敗", None), ("「沒有」", "其實是不知道", "bios"), ("建一個", "這次讀得到：已經有", "c"), ("清成 0 bytes", "資料沒了", "bios"))):
        f.labeled(x, 38, 160 if x < 720 else 150, 56, t, sub=s, role=r)
    for x in (290, 490, 690):
        f.line(x, 66, x + 38 if x < 690 else x + 28, 66)
    for x, (t, s, r) in zip((130, 330, 530), (("找 NOTES.TXT", "這次讀失敗", None), ("「不知道」", "-2，不是 -1", "c"), ("open 回 -5", "檔案原封不動", "dev"))):
        f.labeled(x, 152, 160, 56, t, sub=s, role=r)
    f.line(290, 180, 328, 180)
    f.line(490, 180, 528, 180)
    f.text(20, 262, "同樣的事也發生在「有沒有人開著」：不知道的時候，不能當成沒有人。", "s-sm")
    return figure(f, "會刪東西的程式，最怕把「問不到」聽成「沒有」。")


def f_parse():
    f = Fig("f-parse", 250, "shell 切 echo c>>log.txt。看到第一個 > 就看下一個字：也是 > 就是接在後面，兩個都改成 0。前面那一段是指令，後面那一段是檔名")
    for i, ch in enumerate("echo c>>log.txt"):
        hot = ch == ">"
        f.labeled(60 + i * 50, 40, 46, 42, "␣" if ch == " " else ch, role="bios" if hot else None)
    f.line(385, 86, 385, 116)
    f.line(435, 86, 435, 116)
    f.text(410, 134, "都改成 0：字串在這裡切開", "s-sm", anchor="middle")
    f.labeled(60, 150, 290, 44, "echo c：指令與參數", role="c")
    f.labeled(460, 150, 340, 44, "log.txt：檔名，append = 1", role="c")
    f.text(20, 230, "「> >」中間有空白、「>>>」三個：第二次又看到 >，一段只能有一個，印語法錯誤。", "s-sm")
    return figure(f, "兩個字的記號：看到第一個，偷看下一個。")


def f_self():
    f = Fig("f-self", 260, "cat a 接到 a 自己。讀到 0 才停：每讀一段就變長一段，檔尾永遠在前面。開始時先問檔尾在哪裡：只讀到那裡，接完就停")
    lane(f, 12, 96, "讀到 0 為止")
    lane(f, 122, 96, "讀到「開始時的」檔尾")
    for i in range(6):
        f.labeled(170 + i * 112, 42, 104, 44, "2 bytes", sub="原本的" if i == 0 else f"第 {i} 次接的", role="asm" if i == 0 else "bios")
    f.text(850, 70, "……", "s-lbl")
    f.labeled(170, 152, 104, 44, "2 bytes", sub="原本的", role="asm")
    f.labeled(282, 152, 104, 44, "2 bytes", sub="接一次", role="dev")
    f.text(400, 178, "開始時問到檔尾是 2：讀完 2 bytes 就停", "s-sm")
    f.text(20, 246, "GNU 的 cat 會先認出「輸入和輸出是同一個檔案」，直接拒絕。", "s-sm")
    return figure(f, "一邊讀一邊寫同一個東西，要先說好讀到哪裡。")


def f_straddle():
    f = Fig("f-straddle", 290, "FAT 變成兩個磁區。第 341 項從 byte 511 開始，佔 12 個 bit：前 4 個 bit 在第一個磁區的最後一個 byte，後 8 個在第二個磁區的第一個 byte。改這一項，兩個磁區都要寫")
    f.labeled(20, 50, 400, 60, "FAT 的第 1 個磁區", sub="byte 0–511：第 0 到 340 項", role="asm")
    f.labeled(480, 50, 400, 60, "FAT 的第 2 個磁區", sub="byte 512–1023：第 342 項以後", role="asm")
    f.labeled(330, 140, 120, 46, "byte 511", role="bios")
    f.labeled(450, 140, 120, 46, "byte 512", role="bios")
    f.line(390, 114, 390, 138)
    f.line(510, 114, 510, 138)
    f.text(450, 206, "第 341 項的 4 個 bit ＋ 8 個 bit", "s-lbl", anchor="middle")
    f.text(20, 244, "以前 FAT 只有一個磁區，每次整份寫回去就好。現在記著哪幾個磁區改過，只寫那幾個。", "s-sm")
    f.text(20, 266, "兩個磁區不能一起寫。斷電剛好在中間，這一項就只對一半：這件事留給日誌（Step 39）。", "s-sm")
    return figure(f, "1.5 個 byte 一項，總有一項會跨在邊界上。")


def f_fsck():
    f = Fig("f-fsck", 290, "fsck.py 在主機上檢查的四件事：兩份 FAT 一樣；每個檔案的鏈走得完，長度和大小對得上；沒有兩個檔案共用 cluster；沒有漏掉的 cluster")
    rows = (("兩份 FAT 一樣", "第一份：9 → 16", "第二份：9 → 0", "只寫了第一份"), ("鏈的長度 = 大小", "1600 bytes 要 4 個", "鏈上只有 2 個", "接新 cluster 時斷了"),
            ("沒有人共用", "A：2 → 9 → 30", "B：30 → 37", "寫一項時弄壞隔壁"), ("沒有漏掉的", "FAT 說 41 有人用", "沒有檔案走得到 41", "刪檔時沒還完"))
    for x, t in ((20, "檢查什麼"), (230, "看到這個"), (450, "又看到這個"), (680, "多半是")):
        f.text(x, 30, t, "s-head")
    for i, (a, b, c, d) in enumerate(rows):
        y = 44 + i * 50
        f.text(20, y + 25, a, "s-lbl")
        f.labeled(230, y, 200, 40, b, role="asm")
        f.labeled(450, y, 200, 40, c, role="bios")
        f.text(680, y + 25, d, "s-sm")
    f.text(20, 272, "kernel 自己讀得回來不算：它看的是記憶體裡的 FAT。重開機之後讀的才是硬碟上的。", "s-sm")
    return figure(f, "同一份規則寫兩次：一次用 C 寫進去，一次用 Python 讀出來。")


FIGS = [f_three, f_seek, f_race, f_locks, f_flags, f_eio, f_parse, f_self, f_straddle, f_fsck]

if __name__ == "__main__":
    figs = {}
    for fn in FIGS:
        h = fn()
        figs[h.split('id="')[1].split('"')[0]] = h
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
