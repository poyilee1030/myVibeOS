#!/usr/bin/env python3
"""寫作用：產生 Step 40 章裡的機制圖，寫進 docs/_build/src/step40.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step40.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step40.py f-seq      # 只印一張

這一章的顏色：紫（c）= 第一顆 CPU 與 kernel，藍綠（asm）= 第二顆 CPU，橘（bios）= 韌體放的、出錯的，綠（dev）= local APIC、對的結果。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step40.body.html"


def f_acpi():
    f = Fig("f-acpi", 250, "從 RSDP 走到 MADT。RSDP 在 0xF5290，指到 RSDT；RSDT 列出好幾張表的位址；其中簽名是 APIC 的那一張列出每一顆 CPU 的 APIC ID")
    f.labeled(20, 60, 180, 56, "RSDP", sub="0x000F5290", role="bios")
    f.text(20, 44, "掃 0xE0000–0xFFFFF", "s-sm")
    f.labeled(270, 60, 180, 56, "RSDT", sub="0x07FE1CAD", role="bios")
    f.line(200, 88, 268, 88)
    f.text(234, 78, "rsdt", "s-sm", anchor="middle")
    f.text(270, 44, "一串位址，每個 4 bytes", "s-sm")
    for i, (t, s) in enumerate((("FACP", "電源"), ("APIC", "這就是 MADT"), ("HPET", "計時器"))):
        f.labeled(520, 20 + 62 * i, 150, 50, t, sub=s, role="bios" if i == 1 else None)
        f.line(450, 88, 518, 45 + 62 * i)
    f.labeled(740, 40, 140, 40, "APIC ID 0", role="c")
    f.labeled(740, 94, 140, 40, "APIC ID 1", role="asm")
    f.line(670, 107, 738, 62)
    f.line(670, 107, 738, 114)
    f.text(20, 226, "每一張表都有簽名與檢查和：全部的 byte 加起來，低 8 位元是 0。不對就當作沒有這張表。", "s-sm")
    return figure(f, "三步走到一份名單。中間的箭頭都是實體位址。")


def f_window():
    f = Fig("f-window", 280, "窗口。實體記憶體 128 MB，前 4 MB 一對一映射；RSDT 在最高處。虛擬位址 0xFEF00000 起四頁是窗口，現在對到 RSDT 那一頁")
    f.text(20, 28, "虛擬位址（kernel 用的）", "s-head")
    f.text(20, 178, "實體記憶體", "s-head")
    f.labeled(20, 42, 150, 46, "0 – 4 MB", sub="kernel 在這裡", role="c")
    f.labeled(330, 42, 130, 46, "0xE0000000", sub="heap", role="c")
    f.labeled(520, 42, 150, 46, "0xFEE00000", sub="local APIC", role="dev")
    f.labeled(700, 42, 180, 46, "0xFEF00000", sub="窗口，4 頁", role="asm")
    f.labeled(20, 192, 150, 46, "0 – 4 MB", role="c")
    f.box(170, 192, 480, 46)
    f.text(410, 219, "其他的 RAM", "s-sm", anchor="middle")
    f.labeled(650, 192, 160, 46, "0x07FE1000", sub="RSDT 從 0xCAD 開始", role="bios")
    f.line(95, 88, 95, 190)
    f.text(105, 140, "一樣的位址", "s-sm")
    f.path("M790,88 L735,190")
    f.text(780, 140, "要看才對過去", "s-sm")
    f.text(20, 266, "直接讀 0x07FE1CAD 會 #PF：那個虛擬位址沒有映射到任何東西。", "s-sm")
    return figure(f, "看完一張表，窗口就可以移去看下一張。")


def f_seq():
    f = Fig("f-seq", 300, "叫醒的順序。第一顆送 INIT，第二顆回到剛通電的樣子；等 10 ms；送 STARTUP 帶頁號 1；第二顆從 0x1000 開始跑，走到 C，把 up 設成 1；第一顆看到就叫下一顆")
    f.text(20, 58, "第 0 顆", "s-head")
    f.text(20, 218, "第 1 顆", "s-head")
    f.line(90, 74, 880, 74, arrow=False)
    f.line(90, 234, 880, 234, arrow=False)
    f.labeled(100, 40, 110, 40, "INIT", role="c")
    f.labeled(225, 40, 170, 40, "等至少 10 ms", dashed=True)
    f.labeled(410, 40, 140, 40, "STARTUP 頁 1", role="c")
    f.labeled(565, 40, 190, 40, "等 up 變成 1", dashed=True)
    f.labeled(770, 40, 110, 40, "叫下一顆", role="c")
    f.labeled(90, 200, 60, 40, "hlt")
    f.labeled(165, 200, 290, 40, "剛通電的樣子，等 STARTUP", dashed=True)
    f.labeled(490, 200, 130, 40, "0x1000", sub="real mode", role="asm")
    f.labeled(630, 200, 110, 40, "ap_main", role="asm")
    f.labeled(750, 200, 60, 40, "up=1", role="asm")
    f.labeled(820, 200, 60, 40, "hlt")
    f.line(155, 80, 175, 198)
    f.line(480, 80, 510, 198)
    f.path("M780,200 L758,84")
    f.text(180, 144, "中斷（IPI）", "s-sm")
    f.text(510, 144, "中斷（IPI）", "s-sm")
    f.text(780, 144, "寫記憶體", "s-sm")
    f.text(20, 280, "去的時候用中斷，因為它還沒有在執行程式。回來的時候只要寫一格記憶體，第一顆一直在看。", "s-sm")
    return figure(f, "一次叫一顆，等它報到再叫下一顆。")


def f_lapic():
    f = Fig("f-lapic", 270, "兩顆 CPU 各有一個 local APIC。都讀 0xFEE00020，第 0 顆讀到 0，第 1 顆讀到 1。第 0 顆寫 ICR，中斷經過匯流排送到第 1 顆")
    for i, (r, n) in enumerate((("c", "第 0 顆 CPU"), ("asm", "第 1 顆 CPU"))):
        x = 40 + 440 * i
        f.box(x, 40, 380, 150, role=r)
        f.text(x + 16, 62, n, "s-head")
        f.labeled(x + 16, 80, 150, 44, "mov 0xFEE00020", sub="讀 ID")
        f.labeled(x + 216, 76, 148, 100, "local APIC", sub=f"ID = {i}", role="dev")
        f.line(x + 166, 102, x + 214, 102)
    f.labeled(56, 134, 150, 40, "寫 ICR：給 1")
    f.line(206, 154, 254, 154)
    f.path("M330,176 L330,222 L770,222 L770,178")
    f.text(550, 214, "INIT、STARTUP", "s-lbl", anchor="middle")
    f.text(20, 256, "讀寫 0xFEE00000 那一頁不會到記憶體去，在 CPU 裡面就被自己的 local APIC 接走了。", "s-sm")
    return figure(f, "同一條指令，在哪一顆上跑，就讀到哪一顆的 ID。")


def f_call():
    f = Fig("f-call", 290, "相對的 call 搬家之後跳錯。在連結的位置，往回跳 d 就到 ap_main；複製到 0x1000 之後，同樣往回跳 d，落在 0xBE8 附近，那裡沒有程式")
    f.text(20, 28, "linker 算的時候", "s-head")
    f.box(20, 40, 860, 50)
    f.labeled(520, 40, 130, 50, "ap_main", role="c")
    f.labeled(700, 40, 160, 50, "跳板", sub="在 kernel 裡", role="asm")
    f.path("M780,90 L780,112 L540,112 L540,92")
    f.text(660, 128, "往回跳 d", "s-lbl", anchor="middle")
    f.text(20, 168, "真的執行的時候", "s-head")
    f.box(20, 180, 860, 50)
    f.labeled(40, 180, 130, 50, "空的", sub="0xBE8", role="bios")
    f.labeled(220, 180, 160, 50, "複製過去的", sub="0x1000", role="asm")
    f.labeled(520, 180, 130, 50, "ap_main", role="c")
    f.labeled(700, 180, 160, 50, "原本的", dashed=True)
    f.path("M300,230 L300,252 L60,252 L60,232")
    f.text(180, 268, "一樣往回跳 d", "s-lbl", anchor="middle")
    return figure(f, "距離沒有變，起點變了。")


def f_path():
    f = Fig("f-path", 270, "第二顆走的路和第一顆當初的對照。GDT、protected mode、載入 CR3、開分頁、堆疊、C。A20、讀磁碟、建頁表、填 IDT 都不用再做")
    steps = (("real mode", "Step 1"), ("GDT", "Step 3"), ("CR0.PE", "Step 3"), ("CR3、CR0.PG", "Step 10"), ("自己的堆疊", "Step 4"), ("ap_main", "C"))
    f.text(20, 28, "第 1 顆 CPU 走的", "s-head")
    for i, (t, s) in enumerate(steps):
        x = 20 + 147 * i
        f.labeled(x, 42, 125, 52, t, sub=s, role="asm")
        if i:
            f.line(x - 22, 68, x - 2, 68)
    f.text(20, 138, "第 0 顆做過、不用再做的", "s-head")
    for i, (t, s) in enumerate((("從磁碟讀 kernel", "Step 2"), ("開 A20", "Step 3"), ("清 .bss", "Step 4"), ("填 IDT", "Step 6"), ("建頁表", "Step 10"))):
        f.labeled(20 + 173 * i, 152, 158, 52, t, sub=s, role="c")
    f.text(20, 240, "清 .bss 尤其不能再做一次：kernel 的全域變數都在那裡，第一顆正在用。", "s-sm")
    return figure(f, "東西都是現成的，它只要把自己的暫存器指過去。")


def f_cr0():
    f = Fig("f-cr0", 250, "CR0 的五個位元。第一顆 PG 1、CD 0、NW 0、WP 1、PE 1。只開 PG 的第二顆 PG 1、CD 1、NW 1、WP 0、PE 1")
    cols = (("PG", "分頁", 1, 1), ("CD", "關快取", 0, 1), ("NW", "不寫回", 0, 1), ("WP", "ring 0 守唯讀", 1, 0), ("PE", "protected mode", 1, 1))
    f.text(20, 100, "第 0 顆", "s-lbl")
    f.text(20, 118, "0x80010011", "s-mono")
    f.text(20, 170, "只開分頁的", "s-lbl")
    f.text(20, 188, "0xE0000011", "s-mono")
    for i, (n, s, a, b) in enumerate(cols):
        x = 150 + 148 * i
        f.text(x + 65, 34, n, "s-head", anchor="middle")
        f.text(x + 65, 54, s, "s-sm", anchor="middle")
        f.labeled(x, 82, 130, 44, str(a), role="c")
        f.labeled(x, 152, 130, 44, str(b), role="asm" if a == b else "bios")
    f.text(20, 230, "橘色是不一樣的。通電（INIT）之後 CD 與 NW 是 1，要軟體自己清掉。", "s-sm")
    return figure(f, "跑得起來，不代表一樣。")


def f_own():
    f = Fig("f-own", 290, "哪些共用、哪些自己一份。中間共用：kernel 程式、頁表、IDT 的內容、GDT。兩邊各自一份：CR3、GDTR、IDTR、TR 暫存器，TSS，堆疊")
    for i, (r, n) in enumerate((("c", "第 0 顆"), ("asm", "第 1 顆"))):
        x = 20 + 620 * i
        f.text(x, 28, n, "s-head")
        f.labeled(x, 42, 240, 44, "CR0 CR3 GDTR IDTR TR", sub="CPU 裡面的暫存器", role=r)
        f.labeled(x, 112, 240, 44, f"TSS，第 {5 + i} 格", sub=f"TR = 0x{0x28 + 8 * i:x}", role=r)
        f.labeled(x, 182, 240, 44, "堆疊", sub="0x90000 往下" if i == 0 else "kmalloc 來的 4 KB", role=r)
    f.text(450, 28, "共用", "s-head", anchor="middle")
    for k, t in enumerate(("kernel 的程式", "頁表", "IDT 的 256 格", "GDT")):
        f.labeled(350, 42 + 48 * k, 200, 38, t, role="dev")
    f.line(260, 64, 348, 110)
    f.line(640, 64, 552, 110)
    f.text(20, 266, "暫存器各自一份，指到的卻是同一份表。所以每顆都要自己 lgdt、lidt、載入 CR3，但是表只要填一次。", "s-sm")
    return figure(f, "只讀的共用；會寫的自己一份。")


FIGS = [f_acpi, f_window, f_seq, f_lapic, f_call, f_path, f_cr0, f_own]
if __name__ == "__main__":
    figs = {}
    for fn in FIGS:
        h = fn()
        figs[h.split('id="')[1].split('"')[0]] = h
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
