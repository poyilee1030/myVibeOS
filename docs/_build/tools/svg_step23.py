#!/usr/bin/env python3
"""寫作用：產生 Step 23 章裡的機制圖，寫進 docs/_build/src/step23.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step23.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step23.py f-layout   # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step23.body.html"


# ---------------------------------------------------------------- 從 shell 到硬碟
def f_path():
    f = Fig("f-path", 330, "echo hello disk > hello.txt 走過的每一層：shell 呼叫 creat、write、close；"
            "kernel 的 file.c 管 fd 與「開著的檔案」；fat.c 配 cluster、寫資料、寫兩份 FAT、改目錄項；"
            "disk.c 加上分割區的位移；ata.c 用 I/O port 寫進硬碟並 flush")
    rows = [("SHELL.ELF（ring 3）", "creat(\"hello.txt\")、write、close", "dev"),
            ("syscall.c", "open 帶 O_CREATE；write 的 fd ≥ 3 是檔案；unlink", "c"),
            ("file.c", "fd 表、開著幾個、每次寫之前從目錄項更新", "asm"),
            ("fat.c", "fat_create、fat_write、fat_unlink", "asm"),
            ("disk.c → ata.c", "+129、outsw、CACHE FLUSH（Step 22）", "cpu")]
    for i, (t, sub, role) in enumerate(rows):
        y = 20 + i * 60
        f.labeled(20, y, 520, 48, t, sub=sub, role=role)
        if i:
            f.line(280, y - 10, 280, y - 2)
    f.text(580, 60, "這一章新寫的是中間三層：", "s-sm")
    f.text(580, 84, "syscall、file、fat 的寫入。", "s-sm")
    f.text(580, 252, "最下面一層是 Step 22 的驅動，", "s-sm")
    f.text(580, 276, "一行都沒改。", "s-sm")
    return figure(f, "從 shell 打一行 echo 到硬碟上的磁區，中間只有五層，每一層只管一件事。")


# ---------------------------------------------------------------- 卷的佈局
def f_layout():
    f = Fig("f-layout", 250, "這個 FAT12 檔案系統的 256 個磁區：磁區 0 是 boot sector（BPB），磁區 1 是第一份 FAT，"
            "磁區 2 是第二份 FAT，磁區 3 到 6 是根目錄（64 項、每項 32 bytes），磁區 7 起是資料區，"
            "一個 cluster 一個磁區，cluster 2 就是磁區 7")
    segs = [(20, 70, "0", "boot", "asm"), (90, 80, "1", "FAT 1", "bios"), (170, 80, "2", "FAT 2", "bios"),
            (250, 180, "3–6", "根目錄", "c"), (430, 450, "7–255", "資料區：cluster 2–250", "dev")]
    for x, w, a, b, role in segs:
        f.labeled(x, 30, w, 56, b, sub="磁區 " + a, role=role)
    f.text(20, 128, "寫一個檔案要動三個地方：資料區的 cluster、兩份 FAT、根目錄的那一項（大小、第一個 cluster）", "s-sm")
    f.text(20, 154, "FAT 的第 n 項 = cluster n 的下一個：0 是空的、0xFFF 是最後一個", "s-sm")
    f.text(20, 180, "目錄項第一個 byte：0x00 之後都沒用過、0xE5 刪掉了", "s-sm")
    return figure(f, "讀只看這張圖的三塊；寫要把三塊一起改對，而且順序要對。")


# ---------------------------------------------------------------- 配 cluster
def f_alloc():
    f = Fig("f-alloc", 300, "寫 BIG.TXT 1300 bytes：第一次寫 1000 bytes，配兩個空的 cluster 接成鏈；第二次從 1000 寫 300 bytes，"
            "跨進第三個 cluster，配一個接在後面。FAT 的項目從 0 變成「下一個是誰」，最後一個是 0xFFF；"
            "目錄項記第一個 cluster 和大小 1300")
    f.text(20, 24, "FAT（空的 cluster 是 0）", "s-head")
    cells = [("a", "0", None), ("b", "0", None), ("c", "0", None)]
    for i, (name, v, role) in enumerate(cells):
        f.labeled(20 + i * 120, 36, 108, 50, "cluster " + name, sub="0：空的", role="c", faint=True)
    f.text(400, 66, "→ 寫 1000 + 300 bytes →", "s-sm")
    after = [("a", "下一個 b"), ("b", "下一個 c"), ("c", "0xFFF：最後")]
    for i, (name, v) in enumerate(after):
        f.labeled(560 + i * 108, 36, 100, 50, "cluster " + name, sub=v, role="dev")
    f.line(662, 61, 666, 61)
    f.labeled(20, 130, 380, 52, "目錄項 BIG.TXT", sub="第一個 cluster = a、大小 = 1300", role="asm")
    f.text(20, 220, "第一次寫：空檔案沒有 cluster → 配 a；寫滿 512 → 配 b、a 指到 b", "s-sm")
    f.text(20, 244, "第二次寫：off = 1000 在 b 裡；b 寫滿 → 配 c、b 指到 c", "s-sm")
    f.text(20, 268, "配的方法：從 cluster 2 往後找第一個值是 0 的（實跑：用掉 3 個，刪掉之後還回 3 個）", "s-sm")
    return figure(f, "檔案長大的時候，舊的最後一個要接到新的：忘了接，後面的資料就不在鏈上。")


# ---------------------------------------------------------------- 12 位元的項目
def f_nibble():
    f = Fig("f-nibble", 280, "FAT12 的兩個項目擠在 3 個 byte：偶數項 n 用 byte n×1.5 的 16 位元字的低 12 位，"
            "奇數項用高 12 位，兩項共用中間那個 byte。寫偶數項只能改低 12 位、保留高 4 位；"
            "寫奇數項只能改高 12 位、保留低 4 位。整個 16 位元字蓋掉會毀了隔壁那一項")
    f.text(20, 24, "3 個 byte = 2 個項目", "s-head")
    f.labeled(20, 36, 180, 48, "byte 3k", sub="偶數項的低 8 位", role="c")
    f.labeled(210, 36, 180, 48, "byte 3k+1", sub="偶數項 4 位 | 奇數項 4 位", role="bios")
    f.labeled(400, 36, 180, 48, "byte 3k+2", sub="奇數項的高 8 位", role="asm")
    f.text(20, 120, "寫偶數項 n：w = (w & 0xF000) | v", "s-sm")
    f.text(20, 144, "寫奇數項 n：w = (w & 0x000F) | (v << 4)", "s-sm")
    f.text(20, 180, "w 是從 byte n + n/2 起讀的 16 位元字（小端序）", "s-sm")
    f.text(20, 216, "忘了 & 0xF000 或 & 0x000F：隔壁那一項的 4 位被清成 0，它的鏈從中間斷掉", "s-sm")
    f.text(20, 240, "一次只寫一個檔案時看不出來（開機測試照過）；兩個檔案輪流變長才會壞", "s-sm")
    return figure(f, "讀 FAT12 要拆、寫 FAT12 要拼：中間那個 byte 一半是別人的。")


# ---------------------------------------------------------------- 寫入的順序
def f_order():
    f = Fig("f-order", 330, "fat_write 寫入的順序與斷電的後果：先寫資料區的磁區，再寫 FAT（兩份），最後改目錄項的大小。"
            "斷在資料之後、FAT 之前：什麼都沒改到。斷在 FAT 之後、目錄項之前：FAT 裡多了沒人用的 cluster，"
            "空間漏掉但檔案沒壞。反過來先寫目錄項，斷電時目錄項會指向還沒寫好的 cluster")
    steps = [("① 資料區", "新的 cluster 寫進資料", "dev"), ("② FAT × 2", "鏈接好、0xFFF", "bios"),
             ("③ 目錄項", "大小、第一個 cluster", "asm")]
    for i, (t, sub, role) in enumerate(steps):
        f.labeled(20 + i * 300, 30, 260, 52, t, sub=sub, role=role)
        if i:
            f.line(20 + i * 300 - 34, 56, 20 + i * 300 - 6, 56)
    f.text(20, 124, "斷在 ① 之後：目錄項與 FAT 都還是舊的 → 檔案和寫之前一樣（蓋掉舊內容的除外）", "s-sm")
    f.text(20, 148, "斷在 ② 之後：FAT 裡多了幾個標成「用了」的 cluster，新檔案沒有目錄項指到 → 漏掉；舊檔案接在自己的鏈上 → 不漏", "s-sm")
    f.text(20, 172, "斷在 ③ 之後：寫完了", "s-sm")
    f.text(20, 216, "反過來（先改目錄項）：斷電時檔案的大小說有 1300 bytes，", "s-sm")
    f.text(20, 240, "cluster 卻還是空的、或屬於別的檔案 → 讀出垃圾，甚至兩個檔案共用 cluster", "s-sm")
    f.text(20, 284, "刪檔反過來：先標目錄項 0xE5，再把 cluster 還回去", "s-sm")
    return figure(f, "對新檔案與變長的檔案，寫入的順序讓「做到一半」仍然安全。蓋掉舊內容時沒有這個保證：資料直接寫在原地。")


# ---------------------------------------------------------------- 兩個 fd
def f_twofd():
    f = Fig("f-twofd", 340, "同一個檔案開兩個 fd：每個 fd 有自己一份 struct fat_file（第一個 cluster、大小）。"
            "fd 3 寫了 10 bytes，配了 cluster、目錄項說大小 10；fd 4 手上那一份還是「沒有 cluster、大小 0」，"
            "寫的時候又配一個新的 cluster，把目錄項改成它：fd 3 的 cluster 漏掉、資料不見。"
            "改法：每次讀寫之前從目錄項更新；開著的檔案不准刪、不准清空")
    f.labeled(20, 20, 260, 52, "fd 3：struct file", sub="cluster x、大小 10", role="dev")
    f.labeled(20, 100, 260, 52, "fd 4：struct file", sub="cluster 0、大小 0（舊的）", role="bios")
    f.labeled(360, 60, 240, 52, "目錄項 T.TXT", sub="cluster x、大小 10", role="asm")
    f.line(284, 46, 356, 78)
    f.path("M284,126 L356,94", dashed=True)
    f.text(630, 70, "沒更新就寫：", "s-sm")
    f.text(630, 94, "配新的 cluster y、改成 y、大小 5", "s-sm")
    f.text(630, 118, "→ x 漏掉、內容只剩 abcde", "s-sm")
    f.labeled(20, 200, 420, 52, "file_write 之前：fat_refresh", sub="從目錄項重新讀 cluster 與大小", role="c")
    f.labeled(460, 200, 420, 52, "open_count[目錄項]", sub="還有人開著：unlink、creat 回 -16", role="c")
    f.text(20, 300, "實驗：拿掉這兩樣，T.TXT 讀出 abcde（5 bytes），開著也刪得掉，最後空的 cluster 少了", "s-sm")
    return figure(f, "fd 是「我讀到哪」，檔案本身只有一份：大小與 cluster 要以磁碟上的目錄項為準。")


# ---------------------------------------------------------------- 重開機
def f_reboot():
    f = Fig("f-reboot", 300, "測試怎麼證明「重開機之後檔案還在」：make 做出 os.img；qemu-check.sh 每次複製成 disk.img 再開，"
            "第一次開機在 shell 寫 KEEP.TXT；QEMU 結束、disk.img 留著；qemu-check.sh -r 不複製、接著開同一個 disk.img，"
            "cat keep.txt 印出 still here")
    f.labeled(20, 30, 170, 52, "make", sub="build/os.img", role="cpu")
    f.labeled(240, 30, 200, 52, "cp → disk.img", sub="每次測試都從乾淨的開始", role="c")
    f.labeled(490, 30, 180, 52, "第一次開機", sub="echo … > keep.txt", role="dev")
    f.labeled(720, 30, 160, 52, "QEMU 結束", sub="disk.img 留著", role="asm")
    for x1, x2 in [(190, 236), (440, 486), (670, 716)]:
        f.line(x1, 56, x2, 56)
    f.labeled(490, 150, 180, 52, "第二次開機（-r）", sub="cat keep.txt", role="dev")
    f.path("M800,84 L800,176 L674,176")
    f.labeled(720, 220, 160, 44, "still here", role="dev", title_cls="s-sm")
    f.line(670, 190, 716, 236)
    f.text(20, 150, "為什麼要複製：", "s-sm")
    f.text(20, 174, "kernel 會寫硬碟，", "s-sm")
    f.text(20, 198, "上一次留下的 KEEP.TXT", "s-sm")
    f.text(20, 222, "會讓下一次的 ls 多一行", "s-sm")
    return figure(f, "持久的意思是：關掉再開還在。所以測試要真的關掉、再開同一顆硬碟。")


# ---------------------------------------------------------------- 名字
def f_names():
    f = Fig("f-names", 270, "8.3 檔名：hello.txt 轉成 11 個 byte 的 HELLO   TXT（名字 8 個、副檔名 3 個，用空白補滿、轉成大寫）。"
            "只收英文字母、數字、底線與減號；名字最多 8 個、副檔名最多 3 個。bad*name.txt 不合，回 -22。"
            "VIBEOS 是卷標的名字：fat_dir 會跳過卷標，建檔時要直接比對 11 個 byte，才不會建出第二個同名的項目")
    chars = list("HELLO") + [" "] * 3 + list("TXT")
    for i, ch in enumerate(chars):
        f.labeled(20 + i * 56, 30, 50, 40, ch if ch != " " else "␣", role="dev" if i < 8 else "asm", title_cls="s-sm")
    f.text(20, 100, "hello.txt → 名字 8 個 + 副檔名 3 個，大寫、空白補滿；目錄項裡沒有「.」", "s-sm")
    f.text(20, 136, "不准：bad*name.txt（*）、averylongname.txt（名字超過 8 個）、a.text（副檔名超過 3 個）", "s-sm")
    f.text(20, 172, "不准：vibeos —— 根目錄裡已經有一個叫 VIBEOS 的卷標", "s-sm")
    f.text(20, 196, "（fat_open 看不到卷標與子目錄，所以建檔時另外比對整個 11 個 byte）", "s-sm")
    return figure(f, "讀的時候寬鬆（不分大小寫），寫的時候嚴格：磁碟上只能留下規格允許的名字。")


FIGS = {"f-path": f_path, "f-layout": f_layout, "f-alloc": f_alloc, "f-nibble": f_nibble, "f-order": f_order,
        "f-twofd": f_twofd, "f-reboot": f_reboot, "f-names": f_names}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        for k in sys.argv[1:]:
            print(FIGS[k]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
