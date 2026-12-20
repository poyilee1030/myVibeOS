#!/usr/bin/env python3
"""寫作用：產生 Step 16 章裡的機制圖，寫進 docs/_build/src/step16.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step16.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step16.py f-disk     # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step16.body.html"


# ---------------------------------------------------------------- 磁碟映像 → 記憶體
def f_disk():
    f = Fig("f-disk", 400, "上面是 os.img：LBA 0 是 Stage 1（512 bytes），LBA 1 到 128 是 Stage 2 加 kernel（補零到 64 KB），"
            "LBA 129 到 384 是 FAT12 映像（128 KB）。下面是第一個 1 MB 的記憶體：Stage 1 在 0x7C00，"
            "kernel 讀到 0x7E00（含 .bss 到 0x124A0），之後是 PMM 的 bitmap；FAT12 映像讀到 0x60000 到 0x7FFFF；"
            "0x80000 到 0x90000 是 kernel_main 的堆疊；0x9FC00 之後是 BIOS 與 VGA")
    f.text(20, 26, "os.img（磁碟，以 LBA 編號）", "s-head")
    x0, w = 20, 860
    segs = [("LBA 0", 1, "Stage 1", "asm"), ("LBA 1–128", 128, "Stage 2 + kernel（64 KB）", "c"),
            ("LBA 129–384", 256, "FAT12 映像（128 KB，fs/ 做的）", "dev")]
    total = sum(n for _, n, _, _ in segs)
    x = x0
    for i, (lab, n, name, role) in enumerate(segs):
        ww = max(70, w * n / total) if i == 0 else (w - 70) * n / (total - 1)
        f.box(x, 38, ww - 4, 44, role=role, rx=3)
        f.ctext(x + (ww - 4) / 2, 65, name, "s-sm")
        f.ctext(x + (ww - 4) / 2, 100, lab, "s-mono")
        segs[i] = (lab, n, name, role, x + (ww - 4) / 2)
        x += ww
    mem = [("0x7C00", 70, "Stage 1", "asm", False), ("0x7E00", 170, "kernel + .bss", "c", False),
           ("0x124A0", 110, "bitmap、空著", None, True), ("0x60000", 200, "RAM disk", "dev", False),
           ("0x80000", 130, "堆疊（往下長）", "bios", False), ("0x9FC00", 150, "BIOS、VGA", None, True)]
    x = 20
    pos = {}
    for addr, ww, name, role, faint in mem:
        f.box(x, 172, ww - 6, 44, role=role, rx=3, faint=faint, dashed=faint)
        f.ctext(x + (ww - 6) / 2, 199, name, "s-sm")
        f.text(x, 236, addr, "s-mono")
        pos[name] = x + (ww - 6) / 2
        x += ww
    f.line(segs[0][4], 106, pos["Stage 1"], 168)
    f.line(segs[1][4], 106, pos["kernel + .bss"], 168)
    f.line(segs[2][4], 106, pos["RAM disk"], 168)
    f.text(20, 270, "↑ 記憶體（第一個 1 MB，PMM 一律不配出去；圖不照比例）", "s-head")
    f.text(20, 306, "BIOS 只讀 LBA 0；其餘都是 Stage 1 用 int 0x13 AH=42h 讀的，分兩段：", "s-sm")
    f.text(20, 328, "① LBA 1 起 128 個 → 0x7E00　② 接著 256 個 → 0x60000。數字只寫在 kernel/layout.h。", "s-sm")
    f.text(20, 362, "bitmap 要在 RAMDISK_ADDR 之前結束：PMM_LOW_LIMIT 的預設值改成 0x60000。", "s-sm")
    return figure(f, "磁碟上連續的三段，讀進記憶體後分在兩個地方：kernel 照舊在 0x7E00，檔案系統整塊放在 0x60000，當成 RAM disk。")


# ---------------------------------------------------------------- 分批讀、不跨 64 KB
def f_chunks():
    f = Fig("f-chunks", 330, "kernel 的 128 個磁區分五次讀：0x7E00 起 32 個、0xBE00 起 32 個、0xFE00 起只讀 1 個（到 0x10000 為止）、"
            "0x10000 起 32 個、0x14000 起剩下的 31 個。每次讀完，段加上 磁區數 × 32。RAM disk 從 0x60000 起，八次各 32 個")
    f.text(20, 26, "kernel：128 個磁區 → 0x7E00（每格寬度照磁區數）", "s-head")
    reads = [(0x07E0, 32), (0x0BE0, 32), (0x0FE0, 1), (0x1000, 32), (0x1400, 31)]
    x0, scale = 20, 860 / 128
    x = x0
    for i, (seg, n) in enumerate(reads):
        ww = max(n * scale, 14)
        role = "bios" if n == 1 else "c"
        f.box(x, 40, ww - 3, 46, role=role, rx=3)
        if n > 1:
            f.ctext(x + (ww - 3) / 2, 60, f"第 {i + 1} 次：{n} 個", "s-sm")
            f.ctext(x + (ww - 3) / 2, 78, f"段 0x{seg:04X}", "s-mono")
        x += ww
    bx = x0 + 64 * scale + 14
    f.line(bx - 1, 34, bx - 1, 96, arrow=False, cls="axis")
    f.text(bx - 70, 114, "0x10000（64 KB 邊界）", "s-sm")
    f.text(bx - 70, 132, "第 3 次只讀 1 個：", "s-sm")
    f.text(bx - 70, 150, "0xFE00 到 0x10000 剛好 512 bytes", "s-sm")
    f.text(20, 192, "每一次（read_lba 的迴圈）", "s-head")
    steps = [("BX = min(剩下, 32, 到邊界的磁區數)", "asm"), ("填 DAP：數量、段、LBA", "asm"),
             ("int 0x13 AH=42h，失敗重試 3 次", "bios"), ("LBA += BX；段 += BX × 32", "asm")]
    for i, (t, role) in enumerate(steps):
        x = 20 + i * 218
        f.labeled(x, 204, 204, 44, t, role=role, title_cls="s-sm")
        if i:
            f.line(x - 12, 226, x - 2, 226)
    f.text(20, 282, "段:偏移 的偏移固定是 0，只動段：一次讀 16 KB，偏移若跟著加，第 4 次就會繞回 0。", "s-sm")
    f.text(20, 304, "RAM disk 從段 0x6000 起，0x60000 本身就對齊 64 KB：八次各 32 個，不會碰到邊界。", "s-sm")
    return figure(f, "一次讀不完就分批讀；每批的目的地用段來推，而且不讓一次傳輸跨過 64 KB 邊界（有些 BIOS 用 ISA DMA 搬資料，跨不過去）。")


# ---------------------------------------------------------------- DAP
def f_dap():
    f = Fig("f-dap", 250, "DAP（Disk Address Packet）16 bytes：第 0 byte 是大小 0x10，第 1 byte 保留 0，"
            "第 2–3 是磁區數，第 4–5 是目的地的偏移，第 6–7 是段，第 8–15 是 64 位元的起始 LBA。"
            "呼叫前 DS:SI 指向它，AH=42h，DL=磁碟號碼；回來 CF=0 表示成功")
    fields = [("0", "0x10", "大小", 1), ("1", "0", "保留", 1), ("2–3", "32", "磁區數", 2), ("4–5", "0", "偏移", 2),
              ("6–7", "0x07E0", "段", 2), ("8–15", "1", "起始 LBA（64 位元）", 8)]
    x, unit = 20, 860 / 16
    f.text(20, 26, "DAP：以第一次讀 kernel 為例", "s-head")
    for off, val, name, n in fields:
        ww = unit * n
        role = "bios" if name in ("磁區數", "段", "起始 LBA（64 位元）") else None
        f.box(x, 40, ww - 3, 50, role=role, rx=3, faint=role is None)
        f.ctext(x + (ww - 3) / 2, 70, val, "s-mono")
        f.ctext(x + (ww - 3) / 2, 112, name, "s-sm" if n > 1 else "s-sm")
        f.ctext(x + (ww - 3) / 2, 132, f"byte {off}" if n > 1 else off, "s-mono")
        x += ww
    f.text(20, 172, "呼叫：AH = 0x42、DL = 開機磁碟、DS:SI = dap。回來：CF = 0 成功；CF = 1 失敗，AH 是錯誤碼。", "s-sm")
    f.text(20, 196, "讀失敗時 BIOS 會把「磁區數」改成實際讀到的數量：重試前要重填（自審抓到的）。", "s-sm")
    f.text(20, 220, "對照 Step 2 的 AH=02h：磁柱、磁頭、磁區全放在暫存器，AL 一次最多 255 個、而且不能跨磁軌。", "s-sm")
    return figure(f, "LBA 擴充讀取的參數放在記憶體裡的一個小封包，暫存器只帶它的位址；這樣才裝得下 64 位元的磁區編號。")


# ---------------------------------------------------------------- FAT12 映像的四塊
def f_fatmap():
    f = Fig("f-fatmap", 300, "fs.img 的 256 個磁區：磁區 0 是 boot sector（BPB），磁區 1 是 FAT #1，磁區 2 是 FAT #2，"
            "磁區 3 到 6 是根目錄（64 項 × 32 bytes），磁區 7 起是資料區，cluster 2 就是磁區 7，"
            "cluster n 在磁區 7 + (n − 2)，最後一個是 cluster 250")
    parts = [("0", "boot sector", "BPB", "asm", 130), ("1", "FAT #1", "", "bios", 90), ("2", "FAT #2", "備份", "bios", 90),
             ("3–6", "根目錄", "64 × 32 bytes", "dev", 160), ("7–255", "資料區", "cluster 2 … 250", "c", 390)]
    x = 20
    f.text(20, 26, "fs.img：256 個磁區，一個 cluster = 1 個磁區", "s-head")
    for sec, name, sub, role, ww in parts:
        f.labeled(x, 40, ww - 6, 56, name, sub=sub or None, role=role)
        f.ctext(x + (ww - 6) / 2, 116, f"磁區 {sec}", "s-mono")
        x += ww
    f.text(20, 158, "BPB 裡的數字決定其他三塊在哪裡（fat_mount 全部算出來，不寫死）：", "s-sm")
    rows = [("root_start", "= reserved + nfats × fatsz", "= 1 + 2 × 1 = 3"),
            ("data_start", "= root_start + 64 × 32 / 512", "= 3 + 4 = 7"),
            ("clusters", "= (256 − 7) / 1", "= 249（< 4085 才是 FAT12）"),
            ("cluster n", "在磁區 data_start + (n − 2)", "cluster 2 = 磁區 7")]
    for i, (a, b, c) in enumerate(rows):
        y = 186 + i * 26
        f.text(36, y, a, "s-mono")
        f.text(170, y, b, "s-mono")
        f.text(520, y, c, "s-sm")
    return figure(f, "FAT 檔案系統只有四塊，大小全寫在第 0 個磁區的 BPB 裡。cluster 從 2 起算，是 FAT 最容易算錯的地方。")


# ---------------------------------------------------------------- 目錄項
def f_dirent():
    f = Fig("f-dirent", 250, "NOTES.TXT 的目錄項 32 bytes：0–10 是名稱 NOTES 加三個空白再加 TXT，11 是屬性 0x20，"
            "12–21 保留，22–23 時間 0，24–25 日期 0x5DE0（2026-12-20），26–27 第一個 cluster 2，28–31 大小 0x640 = 1600")
    fields = [("0–10", "NOTES␣␣␣TXT", "名稱（8 + 3）", 11, "dev"), ("11", "20", "屬性", 1, "bios"),
              ("12–21", "0…", "保留", 10, None), ("22–23", "0", "時間", 2, None), ("24–25", "5DE0", "日期", 2, None),
              ("26–27", "2", "cluster", 2, "c"), ("28–31", "1600", "大小", 4, "c")]
    x, unit = 20, 860 / 32
    f.text(20, 26, "根目錄的第 3 項（從 0 算起；位址 1632，就是上面 od 的那一行）", "s-head")
    for off, val, name, n, role in fields:
        ww = unit * n
        f.box(x, 40, ww - 3, 50, role=role, rx=3, faint=role is None)
        if n >= 2:
            f.ctext(x + (ww - 3) / 2, 70, val, "s-mono")
            f.ctext(x + (ww - 3) / 2, 112, name, "s-sm")
            f.ctext(x + (ww - 3) / 2, 132, off, "s-mono")
        else:
            f.ctext(x + (ww - 3) / 2, 70, val, "s-mono")
            f.ctext(x + (ww - 3) / 2, 132, off, "s-mono")
        x += ww
    f.text(20, 172, "名稱不存「.」：8 個字的主檔名與 3 個字的副檔名，不夠的用空白補，全部大寫。", "s-sm")
    f.text(20, 196, "屬性 0x20 是 archive（一般檔案）；0x08 是卷標、0x10 是子目錄、0x0F 是長檔名的片段。", "s-sm")
    f.text(20, 220, "大小 0 的 EMPTY.TXT 沒有 cluster：第一個 cluster 是 0。", "s-sm")
    return figure(f, "目錄項只告訴你「從哪個 cluster 開始」與「一共多長」；中間經過哪些 cluster，要去問 FAT。")


# ---------------------------------------------------------------- cluster 鏈
def f_chain():
    f = Fig("f-chain", 330, "NOTES.TXT 的 cluster 鏈：目錄項說第一個是 2；FAT[2] = 9，FAT[9] = 16，FAT[16] = 23，"
            "FAT[23] = 0xFFF（最後一個）。資料區裡它們不相鄰：2、9、16、23，中間的 cluster 3 到 8 是空的，"
            "README.TXT 在 cluster 30。最後一個 cluster 只用了 64 bytes")
    f.labeled(20, 34, 170, 50, "目錄項 NOTES.TXT", sub="cluster 2、1600 bytes", role="dev")
    fat = [(2, "9"), (9, "16"), (16, "23"), (23, "0xFFF")]
    for i, (n, v) in enumerate(fat):
        x = 240 + i * 160
        f.labeled(x, 34, 130, 50, f"FAT[{n}] = {v}", role="bios", title_cls="s-mono")
        f.line(x - 36 if i == 0 else x - 28, 59, x - 2, 59)
    f.text(20, 128, "資料區（每格一個 cluster；深色的是 NOTES.TXT）", "s-head")
    x0, cw = 20, 27
    for c in range(2, 33):
        x = x0 + (c - 2) * cw
        role = "c" if c in (2, 9, 16, 23) else ("dev" if c == 30 else None)
        f.box(x, 140, cw - 3, 40, role=role, rx=2, faint=role is None, dashed=role is None)
        if c in (2, 9, 16, 23, 30) or c % 5 == 0:
            f.ctext(x + (cw - 3) / 2, 198, str(c), "s-mono")
    for i, c in enumerate((2, 9, 16, 23)):
        x = x0 + (c - 2) * cw + (cw - 3) / 2
        f.ctext(x, 165, str(i + 1), "s-sm")
    f.text(20, 236, "1–4：讀的順序。照 FAT 走，2 → 9 → 16 → 23；以為檔案連續的話，2 之後讀的是空著的 3。", "s-sm")
    f.text(20, 260, "30 是 README.TXT。mkfat 的第 k 個 cluster 是 2 + (7k mod 249)：EMPTY 不佔，NOTES 拿 k = 0–3，README 拿 k = 4。", "s-sm")
    f.text(20, 284, "1600 = 3 × 512 + 64：最後一個 cluster（23）只用 64 bytes，其餘是 0，要靠目錄項的大小停下來。", "s-sm")
    return figure(f, "檔案 = 一串 cluster，串法寫在 FAT 裡。mkfat 故意讓它們不相鄰，驅動只要偷懶不查 FAT，馬上就讀錯。")


# ---------------------------------------------------------------- FAT12 的 12 位元
def f_fat12():
    f = Fig("f-fat12", 330, "FAT 的第 12、13、14 個 byte 是 00 00 01，裝第 8 項與第 9 項。第 8 項是偶數：從 byte 12 讀 16 位元字 0x0000，"
            "取低 12 位 = 0。第 9 項是奇數：從 byte 13 讀 16 位元字 0x0100，取高 12 位（右移 4）= 0x010 = 16。"
            "如果奇數項也取低 12 位，會得到 0x100 = 256，超出範圍")
    f.text(20, 26, "第 8、9 項擠在 byte 12–14（小端序）", "s-head")
    bs = [("12", "00"), ("13", "00"), ("14", "01")]
    for i, (o, v) in enumerate(bs):
        x = 120 + i * 220
        f.box(x, 40, 100, 46, role="bios", rx=3)
        f.box(x + 104, 40, 100, 46, role="bios", rx=3)
        f.ctext(x + 50, 69, v[1], "s-mono")
        f.ctext(x + 154, 69, v[0], "s-mono")
        f.ctext(x + 102, 106, f"byte {o}：低半 / 高半", "s-sm")
    f.box(120, 120, 320, 12, role="c", rx=2)
    f.text(120, 152, "第 8 項（偶數）= 0x000", "s-mono")
    f.box(444, 120, 320, 12, role="dev", rx=2)
    f.text(444, 152, "第 9 項（奇數）= 0x010 = 16", "s-mono")
    f.text(20, 196, "fat_next(n)：off = n + n / 2；w = byte[off] | byte[off+1] << 8", "s-mono")
    f.text(20, 222, "　偶數 n → w & 0x0FFF　　奇數 n → w >> 4", "s-mono")
    f.text(20, 262, "實驗：奇數項也取低 12 位 → 第 9 項讀成 0x100 = 256，鏈變成 2 9 256，讀檔失敗。", "s-sm")
    f.text(20, 286, "（每格一個 16 進位數字＝4 位元；一項 3 個數字，兩項 6 個數字 = 3 bytes。）", "s-sm")
    return figure(f, "FAT12 為了省空間，每一項只有 12 位元，兩項共用 3 bytes。偶數項與奇數項的取法不同，是 FAT12 驅動最常寫錯的一行。")


# ---------------------------------------------------------------- 根目錄的六種項目
def f_skip():
    f = Fig("f-skip", 330, "fat_dir 走根目錄：第 0 項 VIBEOS 屬性 0x08 是卷標，跳過；第 1 項第一個 byte 0xE5 是刪除了的 OLDFILE.TXT，跳過；"
            "第 2、3、4 項 EMPTY.TXT、NOTES.TXT、README.TXT 是檔案；第 5 項第一個 byte 0x00，後面都是空的，停止。"
            "實驗：拿掉兩個跳過的條件，ls 多出 VIBEOS 與一個開頭是 0xE5 的名字")
    rows = [("0", "VIBEOS", "屬性 0x08：卷標", "跳過", "bios"), ("1", "0xE5 LDFILE␣TXT", "第一個 byte 0xE5：刪除了", "跳過", "bios"),
            ("2", "EMPTY␣␣␣TXT", "檔案，0 bytes，cluster 0", "列出", "c"), ("3", "NOTES␣␣␣TXT", "檔案，1600 bytes，cluster 2", "列出", "c"),
            ("4", "README␣␣TXT", "檔案，131 bytes，cluster 30", "列出", "c"), ("5", "0x00 …", "第一個 byte 0x00：之後都空", "停", "asm")]
    f.text(20, 26, "項", "s-head")
    f.text(60, 26, "名稱（11 bytes）", "s-head")
    f.text(300, 26, "怎麼認", "s-head")
    f.text(760, 26, "fat_dir", "s-head")
    for i, (n, name, why, act, role) in enumerate(rows):
        y = 38 + i * 40
        f.box(14, y, 866, 34, role=role, rx=3, faint=True)
        f.text(26, y + 22, n, "s-mono")
        f.text(60, y + 22, name, "s-mono")
        f.text(300, y + 22, why, "s-sm")
        f.text(760, y + 22, act, "s-key" if act != "列出" else "s-lbl")
    f.text(20, 296, "實驗（拿掉兩個 continue）：root directory: VIBEOS 0, M-eLDFILE.TXT 0, EMPTY.TXT 0, …", "s-mono")
    return figure(f, "根目錄裡不是每一項都是檔案。0x00 與 0xE5 看第一個 byte，卷標與子目錄看屬性；漏掉任何一種，ls 就會多出怪東西。")


# ---------------------------------------------------------------- 分層
def f_layers():
    f = Fig("f-layers", 320, "cat notes.txt 的分層：shell 的 cmd_cat 呼叫 fat_open 找目錄項、fat_read 一次要 512 bytes；"
            "fat_read 照 FAT 算出磁區號，呼叫 ramdisk_read；ramdisk_read 從 0x60000 加 磁區號 × 512 複製。"
            "下面一層只認磁區號，上面一層只認檔名與位移")
    layers = [("shell：cmd_ls、cmd_cat", "檔名、位移（off）", "dev"), ("fat.c：fat_dir、fat_open、fat_read", "cluster → 磁區號", "c"),
              ("ramdisk.c：ramdisk_read(lba, n, buf)", "磁區號 → 位址 0x60000 + lba × 512", "bios"),
              ("記憶體 0x60000–0x7FFFF", "Stage 1 開機時讀進來的", "asm")]
    for i, (t, sub, role) in enumerate(layers):
        y = 20 + i * 72
        f.labeled(120, y, 420, 52, t, role=role)
        f.text(570, y + 31, sub, "s-sm")
        if i:
            f.line(330, y - 18, 330, y - 2)
    f.text(20, 46, "上", "s-head")
    f.text(20, 262, "下", "s-head")
    f.text(20, 304, "換成真的磁碟（IDE、AHCI）時只換 ramdisk.c 那一層；FAT 驅動不用改。", "s-sm")
    return figure(f, "block device 是「以磁區為單位讀寫」的介面。檔案系統只跟這個介面說話，不管磁區其實在記憶體裡還是在碟片上。")


FIGS = {"f-disk": f_disk, "f-chunks": f_chunks, "f-dap": f_dap, "f-fatmap": f_fatmap, "f-dirent": f_dirent,
        "f-chain": f_chain, "f-fat12": f_fat12, "f-skip": f_skip, "f-layers": f_layers}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
