#!/usr/bin/env python3
"""寫作用：產生 Step 5 章裡的機制圖，寫進 docs/_build/src/step05.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step05.py          # 全部重寫進原稿
      python3 docs/_build/tools/svg_step05.py f-uart   # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step05.body.html"


# ---------------------------------------------------------------- 模組分工
def f_modules():
    f = Fig("f-modules", 300, "kernel.c 只 include vga.h，呼叫 vga_init、vga_write、vga_putchar。vga.c 記住游標與顏色，"
            "寫 0xB8000 的顯示記憶體，透過 io.h 的 outb 寫 CRTC 的 0x3D4、0x3D5 移動游標，每個字再交給 serial.c；"
            "serial.c 透過 io.h 寫 16550 UART 的 0x3F8 起的暫存器。types.h 給所有檔案用")
    f.labeled(20, 20, 200, 50, "kernel.c", "只 #include \"vga.h\"", role="c", title_cls="s-key")
    f.line(220, 45, 278, 45)
    f.ctext(249, 36, "呼叫", "s-sm")
    f.labeled(280, 20, 280, 50, "vga.c", "cursor_row、cursor_col、cur_color", role="c", title_cls="s-key")
    f.line(420, 70, 420, 118)
    f.ctext(470, 100, "每個字", "s-sm")
    f.labeled(280, 120, 280, 50, "serial.c", "等 THR 空、\\n 補成 \\r\\n", role="c", title_cls="s-key")
    f.labeled(620, 20, 260, 50, "顯示記憶體 0xB8000", "80 × 25 × 2 bytes", role="dev")
    f.line(560, 38, 618, 38)
    f.ctext(589, 30, "寫記憶體", "s-sm")
    f.labeled(620, 80, 260, 40, "CRTC 0x3D4 / 0x3D5（游標）", role="dev")
    f.path("M560,58 H590 V100 H618")
    f.labeled(620, 140, 260, 40, "16550 UART：COM1 0x3F8 起", role="dev")
    f.line(560, 152, 618, 160)
    f.labeled(280, 216, 280, 40, "io.h：inb / outb（inline asm）", role="c", title_cls="s-sm")
    f.labeled(20, 216, 200, 40, "types.h：uint8_t…size_t", role="c", title_cls="s-sm")
    f.text(580, 230, "所有 port I/O 都經過 io.h", "s-sm")
    f.text(20, 290, "kernel.c 看不到 0xB8000，也看不到任何 port 號碼：換顯示方式只要改 vga.c。", "s-sm")
    return figure(f, "Step 4 是「算好位址直接寫」；這一步把畫面的事集中到 <code>vga.c</code>，硬體的細節全部藏在模組後面。")


# ---------------------------------------------------------------- 捲動
def f_scroll():
    f = Fig("f-scroll", 260, "捲動之前畫面 25 列寫滿、游標在第 25 列之後；scroll 把第 1 到 24 列各往上搬一列，共 1920 格，"
            "原本的第 0 列被擠掉；第 24 列填成目前顏色的空白，游標停在第 24 列。印了 47 列之後，畫面最上面剩 line 22")
    def screen(x, title, rows, hl=None):
        f.text(x, 24, title, "s-head")
        for i, (txt, role, dashed) in enumerate(rows):
            y = 36 + i * 30
            f.box(x, y, 300, 26, role=role, rx=2, dashed=dashed, faint=dashed)
            f.text(x + 8, y + 18, txt, "s-mono" if not dashed else "s-sm")
    screen(20, "捲動前", [("第 0 列：line 0", None, True), ("第 1 列：line 1", "dev", False), ("…", None, False),
                          ("第 24 列：line 23", "dev", False), ("要寫第 25 列 → row = 25", None, True)])
    f.labeled(350, 90, 190, 60, "scroll()", "第 1–24 列往上搬一列", role="c", title_cls="s-key")
    f.line(322, 120, 348, 120)
    f.line(540, 120, 566, 120)
    screen(570, "捲動後", [("第 0 列：line 1", "dev", False), ("…", None, False), ("第 23 列：line 23", "dev", False),
                           ("第 24 列：空白（目前顏色）", "c", False), ("游標停在第 24 列", None, True)])
    f.text(20, 200, "24 列 × 80 格 = 1920 次 16-bit 的複製（第 88–92 行），再把最後一列填空白（第 94–96 行）。", "s-sm")
    f.text(20, 220, "空白用目前的顏色：最後設的是綠色，所以畫面截圖裡的游標列是綠的。", "s-sm")
    f.text(20, 246, "kernel 印了 47 列：前 23 列被擠掉了（banner 2 列加 line 1–21），畫面最上面是 line 22。捲出去的內容沒有保留。", "s-sm")
    return figure(f, "捲動就是記憶體搬移：第 1–24 列往上搬一格，最後一列清空。之前的內容沒有地方存，捲出去就沒了。")


# ---------------------------------------------------------------- Tab 與退格
def f_tabbs():
    f = Fig("f-tabbs", 250, "Tab 的算法 cursor_col 加 8 再把低 3 位清掉：第 0 欄到 8、第 5 欄到 8、第 8 欄到 16。"
            "退格只把游標左移一格，不擦字：印 backspaceXX 之後兩個退格，游標回到第一個 X，接著印的兩個驚嘆號蓋掉 XX，畫面上是 backspace!!")
    f.text(20, 24, "Tab：(cursor_col + 8) & ~7", "s-head")
    for i in range(17):
        x = 20 + i * 24
        stop = i % 8 == 0
        f.box(x, 36, 22, 26, role="dev" if stop else None, rx=2)
        f.ctext(x + 11, 54, str(i), "s-mono")
    for frm, to, y in [(0, 8, 84), (5, 8, 102), (8, 16, 120)]:
        f.path(f"M{31 + frm * 24},{66} V{y} H{31 + to * 24} V{68}")
        f.text(31 + frm * 24 + 4, y + 14, f"{frm} → {to}", "s-sm")
    f.text(20, 160, "加 8 再清掉低 3 位元 = 下一個 8 的倍數", "s-sm")
    # backspace
    x0 = 470
    f.text(x0, 24, "退格只移游標：backspaceXX\\b\\b!!", "s-head")
    seq = list("backspaceXX")
    for row, (cells, cur, label) in enumerate([
            (seq, 11, "印完 backspaceXX"), (seq, 9, "兩個 \\b：游標回到第 9 欄"),
            (list("backspace!!"), 11, "印 !!：蓋掉 XX")]):
        y = 40 + row * 64
        f.text(x0, y + 8, label, "s-sm")
        for i, c in enumerate(cells):
            hl = c in "X!"
            f.box(x0 + i * 32, y + 14, 30, 26, role="dev" if hl else None, rx=2)
            f.ctext(x0 + i * 32 + 15, y + 32, c, "s-key" if hl else "s-mono")
        cx = x0 + cur * 32 + 15
        f.raw(f'<line x1="{cx - 12:g}" y1="{y + 44}" x2="{cx + 12:g}" y2="{y + 44}" stroke="var(--c-dev)" stroke-width="3"/>')
    f.text(x0, 238, "綠色底線是游標。Step 12 的 shell 要真的擦字，就得印 \\b 空白 \\b。", "s-sm")
    return figure(f, "兩個控制字元都只動游標：Tab 跳到下一個 8 的倍數，退格往左一格。真正寫進顯示記憶體的只有一般字元。")


# ---------------------------------------------------------------- CRTC
def f_crtc():
    f = Fig("f-crtc", 290, "CRTC 有幾十個暫存器，只用兩個 port：先寫暫存器編號到 0x3D4，再從 0x3D5 讀寫內容。"
            "游標位置是格號 row 乘 80 加 col，16 bits 拆成兩半：暫存器 14 放高 byte、暫存器 15 放低 byte。"
            "游標形狀：暫存器 0x0A 設起始掃描線 14、bit 5 清掉才會顯示；暫存器 0x0B 設結束掃描線 15，畫成格子底部的一條橫線")
    f.text(20, 24, "update_hw_cursor（第 64–70 行）：游標在第 24 列第 0 欄", "s-head")
    f.text(20, 50, "pos = 24 × 80 + 0 = 1920 = 0x0780", "s-key")
    steps = [("outb 0x3D4 ← 14", "選「位置高 byte」"), ("outb 0x3D5 ← 0x07", "pos >> 8"),
             ("outb 0x3D4 ← 15", "選「位置低 byte」"), ("outb 0x3D5 ← 0x80", "pos & 0xFF")]
    for i, (a, b) in enumerate(steps):
        x = 20 + (i % 2) * 290
        y = 64 + (i // 2) * 62
        f.labeled(x, y, 270, 50, a, b, role="c", title_cls="s-key")
        if i % 2 == 0:
            f.line(x + 270, y + 25, x + 288, y + 25)
    f.text(20, 206, "index port 0x3D4 選暫存器、data port 0x3D5 讀寫它：一個暫存器要兩次 outb。", "s-sm")
    # cell shape
    gx = 640
    f.text(gx, 24, "游標形狀（enable_hw_cursor）", "s-head")
    for line in range(16):
        y = 40 + line * 12
        on = line in (14, 15)
        f.box(gx, y, 120, 11, role="dev" if on else None, rx=1, faint=not on)
        f.text(gx + 128, y + 9, str(line), "s-mono")
    f.text(gx + 150, 214, "← 0x0A：起始 14", "s-sm")
    f.text(gx + 150, 232, "← 0x0B：結束 15", "s-sm")
    f.text(gx, 254, "一格 16 條掃描線，游標畫第 14–15 條；", "s-sm")
    f.text(gx, 272, "0x0A 的 bit 5 要清成 0 才會顯示", "s-sm")
    f.text(20, 244, "游標不在顯示記憶體裡：是顯示卡照暫存器 14、15 的值，自己在那一格畫出來的。", "s-sm")
    f.text(20, 264, "所以 vga_putchar 每印一個字，最後都要呼叫一次 update_hw_cursor。", "s-sm")
    return figure(f, "閃爍的游標是顯示卡自己畫的，位置和形狀都放在 CRTC 的暫存器裡；兩個 port 一個選暫存器、一個寫值。")


# ---------------------------------------------------------------- extended asm
def f_asm():
    f = Fig("f-asm", 270, "io.h 的 outb：樣板 outb %0, %1，%0 是第一個運算元 val，限制字 a 讓它放 AL；%1 是 port，限制字 Nd 讓它是 0 到 255 的常數或放 DX。"
            "編出來的機器碼：mov $0x3d4,%edx 再 out %al,(%dx)，port 大於 255 所以走 DX；inb 的輸出用 =a，從 AL 取回結果")
    f.text(20, 24, "static inline void outb(uint16_t port, uint8_t val)（io.h 第 16 行）", "s-head")
    parts = [("__asm__ volatile (", "c", 140), ('"outb %0, %1"', "c", 140), (": :", None, 46), ('"a"(val),', "c", 110),
             ('"Nd"(port)', "c", 110), (");", None, 30)]
    x = 20
    pos = {}
    for t, r, w in parts:
        f.box(x, 36, w, 34, role=r, rx=3, dashed=r is None, faint=r is None)
        f.ctext(x + w / 2, 58, t, "s-mono")
        pos[t] = x + w / 2
        x += w + 6
    # explanations
    f.path(f"M{pos[chr(34) + 'a' + chr(34) + '(val),']},70 V100")
    f.labeled(pos['"a"(val),'] - 90, 102, 180, 46, "val → AL", "out 規定資料從 AL 出去", role="cpu", title_cls="s-key")
    f.path(f"M{pos[chr(34) + 'Nd' + chr(34) + '(port)']},70 V160")
    f.labeled(pos['"Nd"(port)'] - 20, 162, 230, 46, "port → 立即數或 DX", "N：0–255 的常數；d：EDX 家族", role="cpu", title_cls="s-key")
    f.path(f"M{pos['__asm__ volatile (']},70 V100")
    f.labeled(20, 102, 240, 46, "volatile", "沒有輸出的 asm 本來就算 volatile", role="c", title_cls="s-key")
    f.text(20, 236, "objdump 看到的（vga.c 呼叫 outb(0x3D4, …)）：", "s-sm")
    f.text(20, 256, "mov $0x3d4,%edx　out %al,(%dx)　── static inline 直接展開，沒有 call", "s-key")
    f.text(720, 120, "inb 反過來：", "s-sm")
    f.text(720, 138, "\"=a\"(ret) 是輸出，", "s-sm")
    f.text(720, 156, "指令做完從 AL 取回", "s-sm")
    return figure(f, "限制字就是在告訴 gcc「這條指令的運算元只能放哪裡」。<code>out</code> 只接受 AL 加上立即數或 DX，<code>\"a\"</code>、<code>\"Nd\"</code> 正好對應。")


# ---------------------------------------------------------------- 16550 UART
def f_uart():
    f = Fig("f-uart", 330, "16550 UART 從 0x3F8 起的 6 個暫存器：+0 是資料（DLAB 為 1 時是除數低 byte），+1 是中斷致能（DLAB 為 1 時是除數高 byte），"
            "+2 是 FIFO 控制，+3 是線路控制 LCR、bit 7 是 DLAB，+4 是數據機控制，+5 是線路狀態 LSR。serial_init 的順序：關中斷、"
            "開 DLAB、除數 3 也就是 115200 除以 3 等於 38400 bps、LCR 0x03 是 8N1 並關掉 DLAB、FCR 0xC7 開 FIFO、MCR 0x0B。"
            "送一個 byte 之前要等 LSR 的 bit 5")
    f.text(20, 24, "COM1 的暫存器（0x3F8 + 位移）", "s-head")
    regs = [("+0", "資料 THR / RBR", "DLAB=1：除數低 byte"), ("+1", "中斷致能 IER", "DLAB=1：除數高 byte"),
            ("+2", "FIFO 控制 FCR", ""), ("+3", "線路控制 LCR", "bit 7 = DLAB"), ("+4", "數據機控制 MCR", ""),
            ("+5", "線路狀態 LSR", "bit 5 = THR 空了")]
    for i, (o, n, d) in enumerate(regs):
        y = 36 + i * 40
        f.labeled(20, y, 50, 34, o, role="dev", title_cls="s-key")
        f.text(80, y + 15, n, "s-lbl")
        f.text(80, y + 31, d, "s-sm")
    x = 330
    f.text(x, 24, "serial_init（serial.c 第 18–24 行）", "s-head")
    seq = [("+1 ← 0x00", "關掉中斷"), ("+3 ← 0x80", "打開 DLAB：+0、+1 變成除數"), ("+0 ← 3、+1 ← 0", "115200 ÷ 3 = 38400 bps"),
           ("+3 ← 0x03", "8 資料位元、無同位、1 停止（8N1），關 DLAB"), ("+2 ← 0xC7", "開 FIFO、清空收發"),
           ("+4 ← 0x0B", "DTR、RTS、OUT2")]
    for i, (a, b) in enumerate(seq):
        y = 36 + i * 40
        f.labeled(x, y, 150, 34, a, role="c", title_cls="s-key")
        f.text(x + 160, y + 22, b, "s-sm")
    f.text(20, 290, "serial_write_byte：while ((inb(0x3FD) & 0x20) == 0) {}，再 outb(0x3F8, b)。不等就寫，會蓋掉還沒送出的 byte。", "s-sm")
    f.text(20, 312, "QEMU 的模擬 UART 不在乎鮑率；實體機器上這些都要對，接收端也要設成 38400 8N1。", "s-sm")
    return figure(f, "同一個位址在 DLAB 開關時代表不同的暫存器：先開 DLAB 寫除數，再關掉它，+0 才變回資料暫存器。")


# ---------------------------------------------------------------- print_dec
def f_printdec():
    f = Fig("f-printdec", 220, "print_dec(4294967295)：迴圈每次取 n 除以 10 的餘數，從個位數開始存進 buf，buf[0] 是 5、buf[9] 是 4；"
            "再從 buf[9] 往回印，畫面上是 4294967295。buf 有 10 格，剛好放得下 32-bit 無號數的最大值")
    digits = "4294967295"
    f.text(20, 24, "存進 buf：每次 buf[i++] = '0' + n % 10；n /= 10", "s-head")
    for i, d in enumerate(reversed(digits)):
        x = 20 + i * 54
        f.box(x, 36, 50, 34, role="c", rx=3)
        f.ctext(x + 25, 58, d, "s-key")
        f.ctext(x + 25, 86, f"buf[{i}]", "s-mono")
    f.text(20 + 10 * 54 + 10, 58, "← 個位數先進來", "s-sm")
    f.path("M560,96 V112 H45 V128")
    f.text(300, 108, "再從 buf[9] 往回印：buf[--i]", "s-sm", anchor="middle")
    for i, d in enumerate(digits):
        x = 20 + i * 54
        f.box(x, 132, 50, 34, role="dev", rx=3)
        f.ctext(x + 25, 154, d, "s-key")
    f.text(20 + 10 * 54 + 10, 154, "畫面上的順序", "s-sm")
    f.text(20, 200, "% 10 與 / 10 都是 32-bit 的運算，不需要 libgcc；n = 0 時迴圈一次都不跑，所以要特別印一個 '0'。", "s-sm")
    return figure(f, "除法一次只能拆出最低位，所以數字是倒著拆出來的；先存起來再反過來印，就是沒有 <code>printf</code> 時的十進位輸出。")


FIGS = {"f-modules": f_modules, "f-scroll": f_scroll, "f-tabbs": f_tabbs, "f-crtc": f_crtc, "f-asm": f_asm,
        "f-uart": f_uart, "f-printdec": f_printdec}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
