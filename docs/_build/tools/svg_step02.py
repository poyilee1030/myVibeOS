#!/usr/bin/env python3
"""寫作用：產生 Step 2 章裡的機制圖，寫進 docs/_build/src/step02.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step02.py          # 全部重寫進原稿
      python3 docs/_build/tools/svg_step02.py f-regs   # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step02.body.html"


# ---------------------------------------------------------------- 兩段的分工
def f_stages():
    f = Fig("f-stages", 260, "左：Stage 1 是 boot.S，由 BIOS 載入磁碟第 1 個磁區到 0x7C00，最多 510 bytes，工作是設段暫存器、"
            "用 int 0x13 讀磁碟、失敗報錯、跳過去。右：Stage 2 是 stage2.S，由 Stage 1 從第 2 個磁區起載到 0x7E00，"
            "大小只受讀幾個磁區限制，這一步 2 個磁區，Step 6 變成 16 個；這一步只印字，之後開 A20、切 protected mode、呼叫 C")
    f.labeled(20, 20, 140, 40, "BIOS", "只讀一個磁區", role="bios")
    f.line(160, 40, 208, 40)
    f.box(210, 14, 300, 220, role="asm")
    f.text(360, 40, "Stage 1：boot/boot.S", "s-lbl", anchor="middle", weight="700")
    rows1 = [("誰載入", "BIOS"), ("磁碟", "第 1 個磁區"), ("記憶體", "0x7C00–0x7DFF"), ("大小", "最多 510 bytes＋簽名"),
             ("要做的事", "設段暫存器與堆疊"), ("", "int 0x13 讀磁碟、失敗報錯"), ("", "ljmp 到 0x7E00")]
    for i, (k, v) in enumerate(rows1):
        f.text(226, 70 + i * 22, k, "s-sm")
        f.text(296, 70 + i * 22, v, "s-lbl" if i < 4 else "s-sm")
    f.line(510, 124, 576, 124)
    f.ctext(543, 116, "int 0x13", "s-key")
    f.box(578, 14, 302, 220, role="asm")
    f.text(729, 40, "Stage 2：boot/stage2.S", "s-lbl", anchor="middle", weight="700")
    rows2 = [("誰載入", "Stage 1"), ("磁碟", "第 2 個磁區起"), ("記憶體", "0x7E00 起"), ("大小", "這一步 2 個磁區，Step 6 起 16 個"),
             ("要做的事", "這一步：印兩行字"), ("", "之後：A20、GDT、protected mode"), ("", "Step 4 起：呼叫 C kernel")]
    for i, (k, v) in enumerate(rows2):
        f.text(594, 70 + i * 22, k, "s-sm")
        f.text(664, 70 + i * 22, v, "s-lbl" if i < 4 else "s-sm")
    f.text(20, 254, "0x7E00 = 0x7C00 + 512：Stage 2 緊接在 Stage 1 後面。跳過去之後 Stage 1 用不到了，但沒被覆蓋。", "s-sm")
    return figure(f, "BIOS 只肯讀一個磁區，這改不了；能改的是讓那個磁區去讀其他磁區。Stage 1 只做搬運，真正的工作在沒有大小限制的 Stage 2。")


# ---------------------------------------------------------------- int 0x13 的暫存器
def f_regs():
    f = Fig("f-regs", 330, "int 0x13 AH = 02h 讀磁區的參數全放在暫存器：AX 的 AH 是功能號 02h、AL 是磁區數 2；CX 的 CH 是磁柱低 8 位 0，"
            "CL 的 bit 0 到 5 是磁區號 2（從 1 起算）、bit 6 到 7 是磁柱高 2 位；DX 的 DH 是磁頭 0、DL 是開機時存下的磁碟編號；"
            "ES:BX 是 0000:7E00，讀進來的資料放這裡。回來時 CF 等於 0 表示成功，等於 1 表示失敗、AH 是錯誤碼")
    f.text(20, 24, "呼叫前要填的暫存器（boot.S 第 64–76 行），每格是一個 byte", "s-head")
    rows = [
        ("AX", [("AH", "0x02", "功能：讀磁區"), ("AL", "2", "讀幾個磁區（KERNEL_SECTORS）")]),
        ("CX", [("CH", "0", "磁柱低 8 位"), ("CL", "2", "磁區號（從 1 起算）")]),
        ("DX", [("DH", "0", "磁頭"), ("DL", "boot_drive", "磁碟編號（BIOS 給的）")]),
    ]
    for r, (reg, halves) in enumerate(rows):
        y = 40 + r * 62
        f.text(20, y + 30, reg, "s-key")
        for h, (nm, val, desc) in enumerate(halves):
            x = 60 + h * 200
            f.labeled(x, y, 196, 50, f"{nm} = {val}", desc, role="cpu", title_cls="s-key")
    # CL bits
    f.text(480, 124, "CL 拆開來看", "s-lbl")
    bits = [("7", "c"), ("6", "c"), ("5", "0"), ("4", "0"), ("3", "0"), ("2", "0"), ("1", "1"), ("0", "0")]
    for i, (b, v) in enumerate(bits):
        x = 480 + i * 46
        cyl = v == "c"
        f.box(x, 132, 42, 30, role=None if cyl else "cpu", rx=3, dashed=cyl, faint=cyl)
        f.ctext(x + 21, 152, "0" if cyl else v, "s-key" if not cyl else "s-mono")
        f.ctext(x + 21, 176, b, "s-mono")
    f.text(480 + 46, 196, "磁柱高 2 位", "s-sm", anchor="middle")
    f.text(480 + 92 + 3 * 46, 196, "磁區號 = 000010 = 2", "s-sm", anchor="middle")
    # ES:BX
    y = 226
    f.text(20, y + 30, "ES:BX", "s-key")
    f.labeled(60, y, 196, 50, "ES = 0x0000", "段", role="cpu", title_cls="s-key")
    f.labeled(260, y, 196, 50, "BX = 0x7E00", "偏移", role="cpu", title_cls="s-key")
    f.text(470, y + 22, "→ 實體位址 0x0000 × 16 + 0x7E00 = 0x7E00", "s-lbl")
    f.text(470, y + 42, "BIOS 把讀到的 bytes 原封不動放在這裡", "s-sm")
    f.text(20, 318, "回來時：CF = 0 成功（jnc read_ok）；CF = 1 失敗，AH 是錯誤碼。AX 會被改掉，所以 boot_drive、retry_count 都存在記憶體。", "s-sm")
    return figure(f, "<code>int 0x13</code> 像一個用暫存器傳參數的函式呼叫：AH 選功能，其他暫存器各管一件事，CF 是回傳值。")


# ---------------------------------------------------------------- CHS
def f_chs():
    f = Fig("f-chs", 300, "旋轉磁碟的三個座標：磁頭選哪一面，磁柱選哪一圈，磁區選圈上的哪一段，磁區號從 1 起算。"
            "磁柱 0、磁頭 0 的那一圈上，磁區 1 是開機磁區（Stage 1），磁區 2、3 是 Stage 2。"
            "只讀第一圈時磁柱與磁頭都是 0，不需要知道磁碟的幾何。LBA 從 0 起算，LBA 等於 CHS 的磁區號減 1")
    import math
    cx, cy, R = 200, 150, 120
    # rings
    for r in (R, R - 36, R - 72):
        f.raw(f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="none" stroke="var(--hair)" stroke-width="1.5"/>')
    f.raw(f'<circle cx="{cx}" cy="{cy}" r="14" fill="var(--panel-2)" stroke="var(--hair)"/>')
    # outer ring sectors (first track = cylinder 0, outermost)
    n = 12
    for k in range(n):
        a = -math.pi / 2 + k * 2 * math.pi / n
        x1, y1 = cx + (R - 36) * math.cos(a), cy + (R - 36) * math.sin(a)
        x2, y2 = cx + R * math.cos(a), cy + R * math.sin(a)
        f.raw(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="var(--hair)" stroke-width="1.2"/>')
    colors = {0: "var(--c-asm)", 1: "var(--c-asm)", 2: "var(--c-asm)"}
    for k in range(3):
        a1 = -math.pi / 2 + k * 2 * math.pi / n
        a2 = a1 + 2 * math.pi / n
        ro, ri = R, R - 36
        pts = [(cx + ro * math.cos(a1), cy + ro * math.sin(a1)), (cx + ro * math.cos(a2), cy + ro * math.sin(a2)),
               (cx + ri * math.cos(a2), cy + ri * math.sin(a2)), (cx + ri * math.cos(a1), cy + ri * math.sin(a1))]
        d = (f"M{pts[0][0]:.1f},{pts[0][1]:.1f} A{ro},{ro} 0 0 1 {pts[1][0]:.1f},{pts[1][1]:.1f} "
             f"L{pts[2][0]:.1f},{pts[2][1]:.1f} A{ri},{ri} 0 0 0 {pts[3][0]:.1f},{pts[3][1]:.1f} Z")
        f.raw(f'<path d="{d}" fill="{colors[k]}" fill-opacity="0.25" stroke="{colors[k]}" stroke-width="1.5"/>')
        am = (a1 + a2) / 2
        f.ctext(cx + (R - 18) * math.cos(am), cy + (R - 18) * math.sin(am) + 4, str(k + 1), "s-key")
    f.text(cx, 18, "磁頭 0 這一面，從上往下看", "s-sm", anchor="middle")
    f.text(cx + R - 4, cy + R - 4, "最外圈 = 磁柱 0", "s-sm")
    # legend / mapping
    x = 420
    f.text(x, 30, "CHS 座標（磁柱 / 磁頭 / 磁區）", "s-head")
    rows = [("0 / 0 / 1", "開機磁區：Stage 1（boot.bin）", "LBA 0"), ("0 / 0 / 2", "Stage 2 的第 1 個磁區", "LBA 1"),
            ("0 / 0 / 3", "Stage 2 的第 2 個磁區", "LBA 2")]
    for i, (c, d, l) in enumerate(rows):
        y = 44 + i * 44
        f.labeled(x, y, 100, 36, c, role="asm", title_cls="s-key")
        f.text(x + 112, y + 23, d, "s-lbl")
        f.text(880, y + 23, l, "s-mono", anchor="end")
    f.text(x, 196, "磁區號從 1 起算，所以 CL = 2 是第二個磁區。", "s-sm")
    f.text(x, 216, "只讀第一圈（硬碟通常 63 個磁區、1.44 MB 軟碟 18 個）：", "s-sm")
    f.text(x, 236, "磁柱、磁頭都是 0，不必知道這顆磁碟的幾何。", "s-sm")
    f.text(x, 262, "LBA（從 0 起算的磁區編號）= 這一圈上的 CHS 磁區號 − 1", "s-sm")
    f.text(20, 292, "磁區數畫成 12 格只是示意；實際每圈的磁區數依磁碟而定。", "s-sm")
    return figure(f, "CHS 是旋轉磁碟的座標。Stage 2 只占第一圈的第 2、3 格，所以 C 和 H 都填 0 就好，這是 repo 能用最簡單寫法的前提。")


# ---------------------------------------------------------------- 讀取與重試
def f_retry():
    f = Fig("f-retry", 400, "Stage 1 的讀取流程：設 ES:BX 為 0x7E00、retry_count 設 3；read_retry 填好 AH 等參數、呼叫 int 0x13；"
            "CF 為 0 就印 read OK、ljmp 到 0x7E00。CF 為 1 時 retry_count 減一，變成 0 就印 DISK READ ERROR 停機；"
            "否則用 AH 等於 0 重置磁碟、把 BX 恢復成 0x7E00，回到 read_retry")
    f.labeled(20, 20, 250, 44, "ES:BX = 0000:7E00", "retry_count = 3（第 64–68 行）", role="asm", title_cls="s-key")
    f.line(145, 64, 145, 84)
    f.labeled(20, 86, 250, 44, "read_retry：填參數", "AH=02、AL、CH、CL、DH、DL（第 71–76 行）", role="asm")
    f.line(145, 130, 145, 150)
    f.labeled(20, 152, 250, 44, "int $0x13", "BIOS 去讀虛擬磁碟（第 77 行）", role="bios", title_cls="s-key")
    f.line(145, 196, 145, 216)
    f.labeled(20, 218, 250, 44, "CF = 0？", "jnc read_ok（第 78 行）", role="asm")
    f.line(270, 240, 330, 240)
    f.text(300, 233, "是", "s-sm", anchor="middle")
    f.labeled(332, 218, 250, 44, "印 read OK", "ljmp $0, $0x7E00（第 98 行）", role="asm")
    f.line(145, 262, 145, 284)
    f.text(155, 278, "否", "s-sm")
    f.labeled(20, 286, 250, 40, "retry_count 減 1（第 81 行）", role="asm")
    f.line(270, 306, 330, 306)
    f.text(300, 299, "是 0", "s-sm", anchor="middle")
    f.labeled(332, 286, 250, 40, "印 DISK READ ERROR、停機", role="asm")
    f.path("M145,326 V365 H618")
    f.text(155, 352, "不是 0", "s-sm")
    f.labeled(620, 340, 260, 50, "AH = 00h：重置磁碟", "BX 恢復成 0x7E00（第 83–86 行）", role="bios")
    f.path("M750,340 V108 H272")
    f.text(760, 220, "jmp read_retry", "s-key")
    return figure(f, "最多讀三次。每次重試都從 <code>read_retry</code> 重新填全部參數，因為 <code>int 0x13</code> 會改掉 AX，連 BX 也重設一次保險。映像只有 512 bytes 時，實跑走的就是右下那條路。")


# ---------------------------------------------------------------- AH=02h 與 AH=42h
def f_lba():
    f = Fig("f-lba", 310, "左：AH 等於 02h 時所有參數放在暫存器，用 CHS 座標，所有 BIOS 和軟碟都支援。"
            "右：AH 等於 42h 時暫存器只放 DL 和 DS:SI，DS:SI 指向記憶體裡 16 bytes 的磁碟位址封包，"
            "內容依序是封包大小、保留、磁區數、緩衝區的偏移與段、8 bytes 的 LBA；要先用 AH 等於 41h 確認支援，軟碟通常不支援")
    f.text(20, 26, "AH = 02h（repo 用的）", "s-head")
    for i, (r, v) in enumerate([("AH", "02h"), ("AL", "磁區數"), ("CH/CL/DH", "CHS 座標"), ("DL", "磁碟"), ("ES:BX", "緩衝區")]):
        f.labeled(20, 40 + i * 36, 110, 30, r, role="cpu", title_cls="s-key")
        f.text(140, 40 + i * 36 + 20, v, "s-sm")
    f.text(20, 236, "全部在暫存器；只到約 8 GB；軟碟也能用", "s-sm")
    f.text(470, 26, "AH = 42h（擴充讀取，LBA）", "s-head")
    for i, (r, v) in enumerate([("AH", "42h"), ("DL", "磁碟"), ("DS:SI", "指向封包 ↓")]):
        f.labeled(470, 40 + i * 36, 90, 30, r, role="cpu", title_cls="s-key")
        f.text(568, 40 + i * 36 + 20, v, "s-sm")
    fields = [("0", 1, "大小 0x10"), ("1", 1, "保留 0"), ("2", 2, "磁區數"), ("4", 4, "緩衝區 偏移:段"), ("8", 8, "LBA（64-bit）")]
    x = 470
    for off, n, lab in fields:
        w = n * 25
        f.box(x, 180, w, 34, role="asm", rx=2)
        f.ctext(x + w / 2, 230, off, "s-mono")
        if w >= 75:
            f.ctext(x + w / 2, 202, lab, "s-sm")
        x += w
    f.line(515, 142, 515, 178)
    f.text(530, 168, "磁碟位址封包（16 bytes，在記憶體裡）", "s-sm")
    f.text(470, 252, "前三格：大小 0x10、保留 0、磁區數（太窄，字寫在這裡）", "s-sm")
    f.text(470, 270, "要先用 AH = 41h 確認支援；軟碟通常不支援", "s-sm")
    f.text(20, 296, "Step 2 只讀第一圈、要能從軟碟開機、空間只有 510 bytes：AH = 02h 最省事。", "s-sm")
    return figure(f, "兩種讀法的差別在參數放哪裡：AH = 02h 全在暫存器，AH = 42h 在記憶體裡多一個 16 bytes 的封包。repo 沒寫理由，這是事後對照。")


# ---------------------------------------------------------------- DL
def f_dl():
    f = Fig("f-dl", 260, "同一個 os.img 從軟碟開機。BIOS 交棒時 DL 是 0x00，Stage 1 存進 boot_drive。用 boot_drive 讀的版本讀到軟碟，"
            "兩行都印出來；把 DL 寫死成 0x80 的版本去讀第一顆硬碟，這台機器沒有硬碟，印出 DISK READ ERROR")
    f.labeled(20, 20, 200, 50, "BIOS 從軟碟開機", "DL = 0x00", role="bios", title_cls="s-lbl")
    f.line(220, 45, 268, 45)
    f.labeled(270, 20, 230, 50, "movb %dl, boot_drive", "第 56 行：趁 DL 還沒被改", role="asm", title_cls="s-key")
    f.path("M385,70 V100 H140 V126")
    f.path("M385,100 H630 V126")
    f.labeled(20, 128, 240, 50, "movb boot_drive, %dl", "repo 的寫法：DL = 0x00", role="asm", title_cls="s-key")
    f.labeled(500, 128, 260, 50, "movb $0x80, %dl", "實驗：寫死成第一顆硬碟", role="asm", title_cls="s-key", dashed=True)
    f.line(140, 178, 140, 196)
    f.line(630, 178, 630, 196)
    f.labeled(20, 198, 240, 46, "讀軟碟（0x00）", "Stage 2 的兩行都印出", role="dev")
    f.labeled(500, 198, 260, 46, "讀第一顆硬碟（0x80）", "沒有硬碟 → DISK READ ERROR", role="dev", dashed=True)
    return figure(f, "DL 是 BIOS 告訴我們「你是從哪顆磁碟來的」。照它讀就一定讀到自己；寫死 0x80 只在剛好從第一顆硬碟開機時對。")


# ---------------------------------------------------------------- .org 與只讀一個磁區
def f_org():
    f = Fig("f-org", 250, "stage2.bin 的 1024 bytes：第 0 到 511 byte 是程式與第一個字串，後面補 0；.org 512 把 msg_sector2 推到第 512 byte，"
            "載入後在 0x8000；.org 1024 補到兩個磁區。讀 2 個磁區時 0x8000 是 Stage2: this text…，讀 1 個磁區時 0x8000 起全是 0，第二行印不出來")
    scale = 0.8
    def strip(y, title, second, faded):
        f.text(20, y - 8, title, "s-lbl")
        f.box(20, y, 512 * scale, 40, role="asm", rx=2)
        f.ctext(20 + 120 * scale, y + 25, "程式＋msg_hello", "s-sm")
        f.ctext(20 + 380 * scale, y + 25, "0", "s-mono")
        f.box(20 + 512 * scale, y, 512 * scale, 40, role=None if faded else "asm", rx=2, dashed=faded, faint=faded)
        f.ctext(20 + 768 * scale, y + 25, second, "s-sm" if faded else "s-key")
    f.text(20, 24, "stage2.bin（0x7E00 起），寬度照比例", "s-head")
    strip(62, "KERNEL_SECTORS = 2（repo）", "Stage2: this text lives in the 2nd sector…", False)
    strip(150, "KERNEL_SECTORS = 1（實驗）", "沒讀進來：0x8000 起全是 00", True)
    for xb, lab in [(0, "0x7E00"), (512, "0x8000（.org 512）"), (1024, "0x8200（.org 1024）")]:
        x = 20 + xb * scale
        f.raw(f'<line class="axis" x1="{x:g}" y1="40" x2="{x:g}" y2="200"/>')
        f.text(min(x, 880), 216, lab, "s-mono", anchor="middle" if 0 < xb < 1024 else ("start" if xb == 0 else "end"))
    f.text(20, 240, "只讀一個磁區時，第一行照常印出、第二行不見；QEMU 的記憶體是 0，實體機可能是亂碼。", "s-sm")
    return figure(f, "<code>.org 512</code> 把一個字串故意放進第二個磁區：印得出來，就證明第二個磁區真的被讀進來了。")


# ---------------------------------------------------------------- Makefile 的檢查擋得住什麼
def f_image():
    f = Fig("f-image", 250, "三種情況：stage2.bin 1024 bytes、Stage 1 讀 2 個磁區，建置與開機都正常；stage2.bin 1000 bytes 不是 512 的倍數，"
            "Makefile 讓建置失敗；stage2.bin 長到 1536 bytes、Stage 1 仍讀 2 個磁區，建置成功，第三個磁區永遠不會被讀進來")
    f.text(20, 24, "os.img = cat boot.bin stage2.bin；磁區 N 是第 (N − 1) × 512 個 byte 起的 512 bytes", "s-head")
    cases = [("repo：1024 bytes，讀 2 個", [1, 1], "建置 ✓、開機 ✓", False),
             ("1000 bytes", [1, 0.55], "Makefile：不是 512 的倍數 → 建置失敗", False),
             ("1536 bytes，仍讀 2 個", [1, 1, 1], "建置 ✓，磁區 4 沒人讀 ✗", True)]
    for r, (title, secs, verdict, bad) in enumerate(cases):
        y = 50 + r * 64
        f.text(20, y + 24, title, "s-lbl")
        x = 230
        f.box(x, y, 90, 36, role="bios", rx=2)
        f.ctext(x + 45, y + 23, "boot.bin", "s-sm")
        x += 92
        for k, frac in enumerate(secs):
            w = 90 * frac
            dashed = bad and k == 2
            f.box(x, y, w, 36, role=None if dashed else "asm", rx=2, dashed=dashed, faint=dashed)
            f.ctext(x + w / 2, y + 23, f"磁區 {k + 2}" if frac == 1 else "488 B", "s-sm")
            x += w + 2
        f.text(x + 14, y + 23, verdict, "s-sm")
    f.text(20, 244, "Makefile 只檢查「512 的倍數」，不知道 boot.S 的 KERNEL_SECTORS；Step 4 改成補零到固定的磁區數。", "s-sm")
    return figure(f, "建置期的檢查只擋得住它知道的事。stage2.bin 和 <code>KERNEL_SECTORS</code> 對不上，要到開機才看得出來。")


FIGS = {"f-stages": f_stages, "f-regs": f_regs, "f-chs": f_chs, "f-retry": f_retry, "f-lba": f_lba,
        "f-dl": f_dl, "f-org": f_org, "f-image": f_image}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
