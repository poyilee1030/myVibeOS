#!/usr/bin/env python3
"""寫作用：產生 Step 3 章裡的機制圖，寫進 docs/_build/src/step03.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step03.py          # 全部重寫進原稿
      python3 docs/_build/tools/svg_step03.py f-a20    # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step03.body.html"


# ---------------------------------------------------------------- 兩種模式怎麼算位址
def f_modes():
    f = Fig("f-modes", 330, "上：real mode 裡段暫存器的值乘 16 再加偏移，就是實體位址，最多到 1 MB 左右；BIOS 服務能用，"
            "預設 16-bit。下：protected mode 裡段暫存器放選擇子，CPU 用它去 GDT 讀一格描述符，取出基底、上限與權限，"
            "基底加偏移是線性位址，可到 4 GB；BIOS 服務不能用，預設 32-bit，C 編譯器的程式碼能跑")
    f.text(20, 26, "real mode（Step 1–2）", "s-head")
    f.labeled(20, 40, 150, 46, "DS = 0x0000", "段暫存器", role="cpu", title_cls="s-key")
    f.line(170, 63, 214, 63)
    f.labeled(216, 40, 110, 46, "× 16", "固定的算法", role="cpu")
    f.line(326, 63, 370, 63)
    f.labeled(372, 40, 150, 46, "+ 偏移 0x7C22", role="cpu", title_cls="s-key")
    f.line(522, 63, 566, 63)
    f.labeled(568, 40, 150, 46, "0x07C22", "實體位址（≤ 1 MB 多一點）", role="cpu", title_cls="s-key")
    f.text(740, 58, "BIOS 服務：能用", "s-sm")
    f.text(740, 76, "預設 16-bit", "s-sm")
    f.text(20, 136, "protected mode（這一章起）", "s-head")
    f.labeled(20, 150, 150, 46, "DS = 0x10", "選擇子", role="cpu", title_cls="s-key")
    f.line(170, 173, 214, 173)
    f.box(216, 150, 150, 140, role="asm")
    f.text(291, 170, "GDT（記憶體裡）", "s-lbl", anchor="middle")
    for i, (sel, nm) in enumerate([("0x00", "null"), ("0x08", "code"), ("0x10", "data")]):
        y = 182 + i * 34
        hl = sel == "0x10"
        f.box(226, y, 130, 28, role="cpu" if hl else None, rx=3)
        f.text(234, y + 19, sel, "s-mono")
        f.text(348, y + 19, nm, "s-key" if hl else "s-sm", anchor="end")
    f.line(366, 264, 410, 264)
    f.labeled(412, 240, 160, 50, "基底 0、上限 4 GB", "權限：可讀寫", role="cpu")
    f.line(572, 265, 616, 265)
    f.labeled(618, 240, 140, 50, "0 + 偏移", "線性位址（≤ 4 GB）", role="cpu", title_cls="s-key")
    f.text(780, 254, "BIOS：不能用", "s-sm")
    f.text(780, 272, "預設 32-bit", "s-sm")
    f.text(20, 220, "CPU 載入段暫存器時", "s-sm")
    f.text(20, 238, "查一次 GDT，結果存在", "s-sm")
    f.text(20, 256, "暫存器內部看不到的欄位", "s-sm")
    f.text(20, 318, "myVibeOS 的 GDT 基底都是 0、上限都是 4 GB（flat model），所以「段」形同虛設，保護留給 Step 10 的 paging。", "s-sm")
    return figure(f, "最大的差別在段暫存器裡放什麼：real mode 放「乘 16 的數」，protected mode 放「GDT 的第幾格」。這一步真正需要的是最右邊那件事：<code>i686-elf-gcc</code> 產生的 32-bit 程式碼只能在下面那列跑。")


# ---------------------------------------------------------------- A20 繞回
def f_a20():
    f = Fig("f-a20", 300, "FFFF:0510 算出的實體位址是 0x100500，二進位第 20 位是 1。A20 開著時這一位照樣送到記憶體，寫的是 0x100500，"
            "0x000500 不變。A20 關著時第 20 位被強制成 0，位址變成 0x000500，寫進去的 0xFF 出現在 0x000500。兩次實跑的 probe 各印出一種結果")
    f.text(20, 26, "FFFF:0510 = 0xFFFF0 + 0x510 = 0x100500", "s-head")
    bits = "100000000010100000000"  # 21 bits of 0x100500
    for i, b in enumerate(bits):
        x = 20 + i * 30
        hl = i == 0
        f.box(x, 40, 28, 30, role="cpu" if hl else None, rx=2)
        f.ctext(x + 14, 60, b, "s-key" if hl else "s-mono")
    f.ctext(34, 88, "A20", "s-key")
    f.text(20 + 21 * 30 + 10, 60, "位元 20 … 0", "s-sm")
    # two cases
    for col, (title, out, res, wrapped) in enumerate([
            ("A20 開（QEMU 開機就是開的）", "0x100500", "probe：兩個位址各自獨立", False),
            ("A20 關（實驗：port 0x92 bit 1 清成 0）", "0x000500", "probe：寫 0x100500 改到了 0x000500", True)]):
        x = 20 + col * 440
        f.text(x, 124, title, "s-lbl")
        f.labeled(x, 136, 190, 44, "位元 20 照樣送出" if not wrapped else "位元 20 被強制成 0", role="dev")
        f.line(x + 190, 158, x + 230, 158)
        f.labeled(x + 232, 136, 170, 44, out, "真正寫到的位址", role="cpu", title_cls="s-key")
        # memory cells
        f.box(x, 200, 190, 34, role="asm" if not wrapped else "asm", rx=3)
        f.text(x + 10, 222, "0x000500 = " + ("0x00" if not wrapped else "0xFF"), "s-key")
        f.box(x + 212, 200, 190, 34, role=None if wrapped else "asm", rx=3, dashed=wrapped, faint=wrapped)
        f.text(x + 222, 222, "0x100500 = " + ("0xFF" if not wrapped else "沒被寫到"), "s-key" if not wrapped else "s-sm")
        f.text(x, 258, res, "s-sm")
    f.text(20, 290, "probe 先把 0x000500 設成 0，再往 FFFF:0510 寫 0xFF，最後讀回 0x000500。", "s-sm")
    return figure(f, "A20 就是位址的第 21 條線。關著時 1 MB 以上的位址被折回 0 附近，和 8086 一樣；這一章只用到 1 MB 以下的位址，所以關著也看不出來。")


# ---------------------------------------------------------------- port 0x92
def f_port92():
    f = Fig("f-port92", 220, "port 0x92 的 8 個位元裡只用兩個：bit 1 是 A20，寫 1 打開；bit 0 是 fast reset，寫 1 機器立刻重置。"
            "enable_a20 先讀 port 0x92，bit 1 已經是 1 就直接返回，QEMU 上走的是這條；否則設 bit 1、清 bit 0 再寫回")
    f.text(20, 26, "port 0x92（System Control Port A）", "s-head")
    for i in range(8):
        b = 7 - i
        x = 20 + i * 50
        role = "dev" if b in (0, 1) else None
        f.box(x, 40, 46, 34, role=role, rx=3, dashed=role is None, faint=role is None)
        f.ctext(x + 23, 62, str(b), "s-mono")
    f.text(20 + 6 * 50 + 23, 96, "A20", "s-key", anchor="middle")
    f.text(20 + 7 * 50 + 23, 96, "reset", "s-key", anchor="middle")
    f.text(20, 122, "bit 1 = 1：打開 A20", "s-sm")
    f.text(20, 140, "bit 0 = 1：機器立刻重置（fast reset）", "s-sm")
    f.text(20, 158, "其他位元這裡不碰，原樣寫回", "s-sm")
    x = 460
    f.labeled(x, 24, 200, 38, "inb $0x92, %al", role="asm", title_cls="s-key")
    f.line(x + 100, 62, x + 100, 76)
    f.labeled(x, 78, 200, 38, "bit 1 已經是 1？", role="asm")
    f.line(x + 200, 97, x + 240, 97)
    f.text(x + 220, 90, "是", "s-sm", anchor="middle")
    f.labeled(x + 242, 78, 178, 38, "ret（QEMU 走這條）", role="asm")
    f.line(x + 100, 116, x + 100, 130)
    f.labeled(x, 132, 200, 38, "orb $0x02；andb $0xFE", role="asm", title_cls="s-key")
    f.line(x + 100, 170, x + 100, 184)
    f.labeled(x, 186, 200, 30, "outb %al, $0x92", role="asm", title_cls="s-key")
    f.text(x + 214, 156, "設 bit 1、清 bit 0", "s-sm")
    return figure(f, "<code>enable_a20</code>（第 72–80 行）在 QEMU 上一進去就返回，它是寫給實體機器的。<code>andb $0xFE</code> 那一步是保命的：少了它，開 A20 的同時可能把機器重置。")


# ---------------------------------------------------------------- 選擇子、GDT、GDTR
def f_gdtr():
    f = Fig("f-gdtr", 300, "lgdt 讀 gdt_descriptor 的 6 bytes：17 00 是 limit 0x17，78 7e 00 00 是基底 0x7E78，存進 GDTR。"
            "選擇子 0x08 的二進位是 index 1、TI 0、RPL 00，CPU 用 GDTR 的基底加 index 乘 8，讀 0x7E80 的 code 描述符；"
            "0x10 是 index 2，讀 0x7E88 的 data 描述符")
    f.text(20, 26, "gdt_descriptor（0x7E90，6 bytes）", "s-head")
    for i, b in enumerate(["17", "00", "78", "7e", "00", "00"]):
        f.box(20 + i * 40, 38, 36, 30, role="asm", rx=3)
        f.ctext(38 + i * 40, 58, b, "s-key")
    f.text(56, 86, "limit 0x17", "s-sm", anchor="middle")
    f.text(176, 86, "基底 0x00007E78", "s-sm", anchor="middle")
    f.line(120, 96, 120, 122)
    f.text(130, 114, "lgdt", "s-key")
    f.labeled(20, 124, 220, 44, "GDTR", "基底 0x7E78、limit 0x17", role="cpu")
    # selector
    f.text(20, 206, "選擇子 0x08 拆開來看", "s-head")
    fields = [("index", "0000000000001", 13), ("TI", "0", 1), ("RPL", "00", 2)]
    x = 20
    for nm, v, n in fields:
        w = n * 16
        f.box(x, 218, w, 30, role="cpu", rx=2)
        f.ctext(x + w / 2, 238, v, "s-mono")
        f.ctext(x + w / 2, 266, nm, "s-sm")
        x += w + 2
    f.text(20, 290, "index = 1 → 位移 1 × 8 = 0x08（低 3 位元這裡都是 0）", "s-sm")
    # GDT in memory
    gx = 520
    f.text(gx, 26, "GDT（0x7E78 起，每格 8 bytes）", "s-head")
    rows = [("0x7E78", "null", "00 00 00 00 00 00 00 00", "0x00"), ("0x7E80", "code", "ff ff 00 00 00 9a cf 00", "0x08"),
            ("0x7E88", "data", "ff ff 00 00 00 92 cf 00", "0x10")]
    for i, (addr, nm, bytes_, sel) in enumerate(rows):
        y = 40 + i * 56
        f.box(gx, y, 300, 46, role="asm" if i else None, rx=3)
        f.text(gx + 10, y + 20, f"{nm}（選擇子 {sel}）", "s-lbl")
        f.text(gx + 10, y + 38, bytes_, "s-mono")
        f.text(gx + 290, y + 20, addr, "s-mono", anchor="end")
    f.path("M240,146 H380 V63 H516")
    f.text(390, 56, "基底", "s-sm")
    f.path("M290,233 H420 V119 H516")
    f.text(430, 112, "基底 + 8", "s-sm")
    f.text(gx, 226, "code 和 data 只差一個 byte：9a 與 92", "s-sm")
    f.text(gx, 244, "（可執行可讀 vs 可讀寫，見下一張圖）", "s-sm")
    return figure(f, "選擇子就是「表頭往後第幾個 byte」。CPU 用 GDTR 找到表，用選擇子找到格子，再把那 8 bytes 拆開。")


# ---------------------------------------------------------------- CR0
def f_cr0():
    f = Fig("f-cr0", 200, "CR0 這一章碰到的位元：bit 31 PG 分頁，Step 10 才開；bit 30 CD、bit 29 NW 是快取，重置時是 1，BIOS 開機途中清成 0；"
            "bit 4 ET 一直是 1；bit 0 PE 由我們設成 1。重置時 CR0 是 0x60000010，切換後是 0x00000011")
    bits = [(31, "PG", "分頁（Step 10）", 0, 0), (30, "CD", "關快取", 1, 0), (29, "NW", "不寫回", 1, 0),
            (4, "ET", "協處理器類型", 1, 1), (0, "PE", "protected mode", 0, 1)]
    f.text(20, 26, "CR0 裡這一章看得到的 5 個位元", "s-head")
    f.text(170, 54, "位元", "s-sm", anchor="end")
    f.text(170, 90, "重置時 0x60000010", "s-sm", anchor="end")
    f.text(170, 126, "切換後 0x00000011", "s-sm", anchor="end")
    for i, (b, nm, desc, r0, r1) in enumerate(bits):
        x = 190 + i * 140
        f.labeled(x, 34, 130, 30, f"{b}：{nm}", role="cpu", title_cls="s-key")
        f.box(x, 72, 130, 28, rx=3, role=None)
        f.ctext(x + 65, 91, str(r0), "s-key")
        changed = r0 != r1
        f.box(x, 108, 130, 28, rx=3, role="asm" if changed else None)
        f.ctext(x + 65, 127, str(r1), "s-key")
        f.ctext(x + 65, 156, desc, "s-sm")
    f.text(190, 186, "CD、NW：BIOS 開機途中清掉（打開快取）　PE：我們在第 49–51 行設的", "s-sm")
    return figure(f, "我們只動了最右邊那一位。<code>movl %cr0, %eax</code>、<code>orl $1</code>、寫回，是「讀出來、改一位、寫回去」，不碰 BIOS 設好的其他位元。")


# ---------------------------------------------------------------- CS 的快取
def f_cscache():
    f = Fig("f-cscache", 260, "三個時間點的 CS。real mode 時 Stage 1 的 ljmp 讓 CS 是 0000、基底 0、上限 0xFFFF、16-bit。"
            "設 PE 之後 CS 一個欄位都沒變，CPU 仍用 16-bit 解碼。ljmp $0x08 之後 CPU 查 GDT 第 1 格，CS 變成 0008、基底 0、上限 0xFFFFFFFF、"
            "屬性 cf9a、32-bit")
    cols = ["選擇子", "基底（內部）", "上限（內部）", "屬性（內部）"]
    rows = [("real mode（Stage 1 ljmp $0, $0x7E00 之後）", ["0000", "00000000", "0000ffff", "16-bit"], None),
            ("設好 CR0.PE 之後（第 49–51 行）", ["0000", "00000000", "0000ffff", "16-bit"], "PE = 1，但 CS 沒人重新載入"),
            ("ljmp $0x08 之後（第 58 行）", ["0008", "00000000", "ffffffff", "cf9a：32-bit"], "CPU 查 GDT[1]，換上 code 段")]
    for j, c in enumerate(cols):
        f.ctext(390 + j * 130, 24, c, "s-sm")
    for i, (title, vals, note) in enumerate(rows):
        y = 36 + i * 74
        f.text(20, y + 24, title, "s-lbl")
        if note:
            f.text(20, y + 44, note, "s-sm")
        for j, v in enumerate(vals):
            changed = i == 2 and j != 1
            f.box(330 + j * 130, y + 6, 122, 34, role="cpu" if changed else None, rx=3)
            f.ctext(391 + j * 130, y + 28, v, "s-key" if changed else "s-mono")
    f.text(20, 250, "最後一列是 info registers 實際讀到的值；前兩列是照 real mode 的規則推出來的。", "s-sm")
    return figure(f, "設 PE 只換了 CPU 的模式，CS 裡快取的還是 real mode 的東西。段暫存器只有在被載入時才查 GDT，CS 只能靠跨段跳躍載入，所以 far jump 一定要緊接在後。")


# ---------------------------------------------------------------- 三連錯
def f_triple():
    f = Fig("f-triple", 220, "拿掉 far jump 之後：CPU 帶著 16-bit 的 CS 往下執行，跳到錯的位址，發生 13 號例外 #GP。"
            "IDT 還沒建，IDTR 指著 real mode 的中斷向量表，處理 #GP 失敗變成 8 號 #DF；處理 #DF 也失敗就是 triple fault，"
            "整台機器重置、BIOS 重新開機，5 秒內重開 23 次")
    steps = [("沒有 ljmp", "繼續跑 16-bit 程式碼", "asm"), ("v=0d：#GP", "一般保護錯誤", "cpu"),
             ("v=08：#DF", "處理例外時又出錯", "cpu"), ("Triple fault", "CPU 放棄", "cpu"), ("重置、重開機", "5 秒內 23 次", "bios")]
    for i, (t, s, r) in enumerate(steps):
        x = 20 + i * 176
        f.labeled(x, 50, 150, 50, t, s, role=r, title_cls="s-key" if i in (1, 2) else "s-lbl")
        if i < 4:
            f.line(x + 150, 75, x + 174, 75)
    f.path("M800,100 V140 H95 V102", dashed=True)
    f.text(450, 156, "又從 Stage 1 開始，又在同一個地方出錯", "s-sm", anchor="middle")
    f.text(20, 30, "-d int,cpu_reset 記下的例外（-no-reboot 那一次）", "s-head")
    f.text(20, 196, "為什麼一路錯下去：IDT 還沒建（Step 6），IDTR 還指著 real mode 的中斷向量表，CPU 讀到的都不是合法的門。", "s-sm")
    f.text(20, 214, "例外編號與順序是實測的；ret 跳錯位址也追蹤過。", "s-sm")
    return figure(f, "沒有 IDT 的 CPU 遇到任何例外，都會這樣一路錯到 triple fault，表現出來就是「不停重開機」。Step 6 的 IDT 就是為了接住它們。")


# ---------------------------------------------------------------- 32-bit 進入點寫 VGA 與 COM1
def f_pmio():
    f = Fig("f-pmio", 300, "protected_mode_entry：先把 DS、ES、FS、GS、SS 都載入 0x10、ESP 設成 0x90000。然後每個字元做兩件事："
            "寫進記憶體 0xB8000 起的 VGA 文字緩衝區，每格 2 bytes，字元加屬性 0x0F，這是記憶體對應 I/O；"
            "再用 outb 寫到 I/O port 0x3F8，也就是 COM1 的資料暫存器，這是 port I/O")
    f.labeled(20, 20, 270, 50, "DS = ES = FS = GS = SS = 0x10", "第 105–110 行：far jump 只換了 CS", role="asm",
              title_cls="s-key")
    f.line(155, 70, 155, 88)
    f.labeled(20, 90, 270, 46, "ESP = 0x90000", "第 111 行：32-bit 的堆疊", role="asm", title_cls="s-key")
    f.line(155, 136, 155, 154)
    f.labeled(20, 156, 270, 46, "每個字元（msg_pm）", "第 115–131 行的迴圈", role="asm")
    f.path("M290,168 H370 V60 H398")
    f.path("M290,190 H370 V230 H398")
    f.text(378, 140, "兩條路", "s-sm")
    f.text(400, 28, "記憶體對應 I/O：movb 寫位址", "s-head")
    for i, (v, r) in enumerate([("'['", "asm"), ("0x0F", "dev"), ("'P'", "asm"), ("0x0F", "dev"), ("'M'", "asm"), ("0x0F", "dev")]):
        f.box(400 + i * 62, 42, 58, 34, role=r, rx=3)
        f.ctext(429 + i * 62, 64, v, "s-key")
    f.text(400, 96, "0xB8000", "s-mono")
    f.text(400, 114, "偶數 byte 是字元、奇數 byte 是屬性（亮白字黑底）；寫下去就出現在畫面左上角", "s-sm")
    f.text(400, 198, "port I/O：outb 寫 I/O 位址", "s-head")
    f.labeled(400, 212, 200, 40, "outb %al, %dx", "DX = 0x3F8", role="asm", title_cls="s-key")
    f.line(600, 232, 650, 232)
    f.labeled(652, 212, 228, 40, "COM1 資料暫存器", "serial 上的 [PM] 那一行", role="dev")
    f.text(400, 276, "QEMU 不初始化 UART 也能輸出；實體機器要先設鮑率（Step 5 補上）。", "s-sm")
    return figure(f, "同一個字元走兩條路出去：VGA 是寫一個記憶體位址，COM1 是寫一個 I/O port。x86 兩種 I/O 都有，後面的驅動兩種都會用到。")


FIGS = {"f-modes": f_modes, "f-a20": f_a20, "f-port92": f_port92, "f-gdtr": f_gdtr, "f-cr0": f_cr0,
        "f-cscache": f_cscache, "f-triple": f_triple, "f-pmio": f_pmio}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
