#!/usr/bin/env python3
"""寫作用：產生 Step 7 章裡的機制圖，寫進 docs/_build/src/step07.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step07.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step07.py f-cascade  # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step07.body.html"


# ---------------------------------------------------------------- 輪詢與中斷
def f_poll():
    f = Fig("f-poll", 250, "上：輪詢，CPU 一直讀裝置的狀態暫存器，資料到了要等下一次讀才發現，閒著時也在空轉。"
            "下：中斷，CPU 執行 hlt 睡著，裝置拉一條線，CPU 做完目前的指令就跳去處理，處理完回來再睡")
    x0, W = 140, 740
    f.text(20, 24, "時間 →", "s-sm")
    f.text(20, 64, "輪詢", "s-lbl")
    for i in range(12):
        x = x0 + i * 60
        f.box(x, 46, 50, 28, role="c", rx=3)
        f.ctext(x + 25, 64, "讀狀態", "s-sm")
    f.raw(f'<line x1="{x0 + 4 * 60 + 52}" y1="36" x2="{x0 + 4 * 60 + 52}" y2="84" stroke="var(--c-dev)" stroke-width="2"/>')
    f.text(x0 + 4 * 60 + 56, 98, "資料到了", "s-sm")
    f.text(x0 + 5 * 60, 112, "← 下一次讀才發現；沒事時也一直在讀", "s-sm")
    f.text(20, 174, "中斷", "s-lbl")
    f.box(x0, 156, 290, 28, role=None, rx=3, dashed=True, faint=True)
    f.ctext(x0 + 145, 174, "hlt：CPU 睡著", "s-sm")
    f.raw(f'<line x1="{x0 + 292}" y1="146" x2="{x0 + 292}" y2="194" stroke="var(--c-dev)" stroke-width="2"/>')
    f.text(x0 + 296, 208, "IRQ", "s-key")
    f.box(x0 + 296, 156, 120, 28, role="asm", rx=3)
    f.ctext(x0 + 356, 174, "handler", "s-sm")
    f.box(x0 + 420, 156, 320, 28, role=None, rx=3, dashed=True, faint=True)
    f.ctext(x0 + 580, 174, "回來，再 hlt", "s-sm")
    f.text(20, 240, "代價：要有 IDT、PIC、stub、EOI；主程式和 handler 共用的資料要小心（下面 PIT 一節的 volatile）。", "s-sm")
    return figure(f, "輪詢是 CPU 一直問「有沒有事」，中斷是裝置有事才叫醒 CPU。這一章的主迴圈就是下面那一列：<code>hlt</code> 睡到計時器叫醒。")


# ---------------------------------------------------------------- 兩顆 PIC 的串接
def f_cascade():
    f = Fig("f-cascade", 330, "主 PIC 的 8 條輸入線 IRQ0 到 7：IRQ0 接 PIT 計時器、IRQ1 接鍵盤、IRQ2 接從 PIC 的輸出。"
            "從 PIC 的 IRQ8 到 15。主 PIC 的輸出接 CPU 的 INTR 腳。主 PIC 的 port 是 0x20 與 0x21，從 PIC 是 0xA0 與 0xA1。"
            "remap 之後主 PIC 送向量 0x20 加線號，從 PIC 送 0x28 加線號")
    def pic(x, y, title, ports, lines, base):
        f.box(x, y, 250, 200, role="dev", rx=6)
        f.text(x + 125, y + 22, title, "s-lbl", anchor="middle", weight="700")
        f.text(x + 125, y + 40, ports, "s-mono", anchor="middle")
        for i, (n, d) in enumerate(lines):
            yy = y + 54 + i * 18
            f.text(x + 12, yy + 4, n, "s-mono")
            f.text(x + 60, yy + 4, d, "s-sm")
        f.text(x + 125, y + 196, base, "s-key", anchor="middle")
    pic(330, 40, "主 PIC（8259）", "command 0x20、data 0x21",
        [("IRQ0", "PIT 計時器（這一章）"), ("IRQ1", "鍵盤（Step 8）"), ("IRQ2", "← 從 PIC 接在這裡"), ("IRQ3", "COM2"),
         ("IRQ4", "COM1"), ("IRQ5–7", "…")], "向量 0x20–0x27")
    pic(20, 100, "從 PIC（8259）", "command 0xA0、data 0xA1",
        [("IRQ8", "RTC"), ("…", ""), ("IRQ12", "PS/2 滑鼠"), ("IRQ14", "主 IDE"), ("IRQ15", "副 IDE"), ("", "")],
        "向量 0x28–0x2F")
    f.path("M270,170 H300 V130 H326")
    f.text(278, 190, "INT", "s-key")
    f.labeled(680, 110, 200, 60, "CPU", "INTR 腳；IF = 1 才收", role="cpu")
    f.line(580, 140, 678, 140)
    f.text(590, 132, "INT＋向量號碼", "s-sm")
    f.labeled(680, 230, 200, 50, "PIT（8254）", "channel 0 輸出", role="dev")
    f.path("M680,255 H650 V96 H582")
    f.text(20, 316, "線號是 QEMU／PC 的慣例配置；這一章只開 IRQ0，其他線全部遮罩。", "s-sm")
    return figure(f, "16 條 IRQ 線分在兩顆晶片上：從 PIC 的輸出接到主 PIC 的 IRQ2，主 PIC 再接 CPU。這個串接是 EOI 要送兩次、開從機的線要連 IRQ2 一起開的原因。")


# ---------------------------------------------------------------- ICW 序列
def f_icw():
    f = Fig("f-icw", 310, "pic_remap 的初始化序列：對兩顆 PIC 的 command port 寫 ICW1 0x11，之後寫到 data port 的三個 byte 依序是 ICW2 向量基底，"
            "主 0x20、從 0x28；ICW3 主從怎麼接，主是 0x04 表示 IRQ2 接了從機，從是 0x02 表示自己接在主機第 2 腳；ICW4 0x01 是 8086 模式。"
            "做完 data port 變回遮罩暫存器，兩顆都寫 0xFF 全部遮罩")
    rows = [("ICW1", "command", "0x11", "0x11", "開始初始化、後面會有 ICW4"), ("ICW2", "data", "0x20", "0x28", "向量基底"),
            ("ICW3", "data", "0x04", "0x02", "主：IRQ2 接從機（bit 2）　從：我在第 2 腳"),
            ("ICW4", "data", "0x01", "0x01", "8086 模式"), ("遮罩", "data", "0xFF", "0xFF", "初始化完 data port = IMR，先全關")]
    f.ctext(190, 24, "主 PIC", "s-head")
    f.ctext(310, 24, "從 PIC", "s-head")
    for i, (k, port, m, s_, d) in enumerate(rows):
        y = 36 + i * 50
        f.labeled(20, y, 100, 40, k, port, role="c", title_cls="s-key")
        f.labeled(140, y, 100, 40, m, "0x20" if port == "command" else "0x21", role="dev", title_cls="s-key")
        f.labeled(260, y, 100, 40, s_, "0xA0" if port == "command" else "0xA1", role="dev", title_cls="s-key")
        f.text(376, y + 25, d, "s-sm")
        if i < 4:
            f.line(70, y + 40, 70, y + 48)
    f.text(20, 298, "8259 沒有「只改向量」的命令：要改就得重新走完 ICW1–ICW4，順序一步都不能錯。每步之間 io_wait 寫一次 port 0x80 等一拍。", "s-sm")
    return figure(f, "ICW1 之後，PIC 把接下來寫到 data port 的三個 byte 依序當成 ICW2、ICW3、ICW4。ICW2 就是 remap 本身：從 8 搬到 0x20。")


# ---------------------------------------------------------------- EOI
def f_eoi():
    f = Fig("f-eoi", 270, "上：有 EOI，IRQ0 進來時 PIC 把服務中暫存器 ISR 的 bit 0 設成 1，handler 結束送 EOI 清掉，下一個 IRQ0 才送得進來，"
            "ticks 一直加。下：拿掉 EOI，ISR 的 bit 0 一直是 1，PIC 以為 IRQ0 還在處理中，之後的 IRQ0 全部擋住，4 秒後 ticks 是 1")
    def lane(y, title, eoi):
        f.text(20, y + 20, title, "s-lbl")
        x = 170
        for k in range(3):
            blocked = (not eoi) and k > 0
            f.box(x, y, 46, 28, role=None if blocked else "dev", rx=3, dashed=blocked, faint=blocked)
            f.ctext(x + 23, y + 18, "IRQ0", "s-sm")
            if not blocked:
                f.box(x + 50, y, 90, 28, role="c", rx=3)
                f.ctext(x + 95, y + 18, "ticks++", "s-sm")
                if eoi:
                    f.box(x + 144, y, 44, 28, role="c", rx=3)
                    f.ctext(x + 166, y + 18, "EOI", "s-key")
            x += 236
        f.text(20, y + 50, "ISR bit 0：" + ("1 → EOI 清成 0 → 下一個才進得來" if eoi else "設成 1 之後沒人清，PIC 擋住之後所有的 IRQ0"), "s-sm")
    lane(40, "有 EOI", True)
    lane(140, "拿掉 EOI", False)
    f.text(20, 24, "時間 →（每 10 ms 一個 IRQ0）", "s-sm")
    f.text(20, 238, "實跑：4 秒後 monitor 讀 ticks = 1。正確的版本 info pic 看到 isr=00：每次都有 EOI。", "s-sm")
    f.text(20, 258, "IRQ 8–15 要對從 PIC 和主 PIC 各送一次：主 PIC 看到的是「IRQ2 在服務中」，也要清。", "s-sm")
    return figure(f, "PIC 記得「哪一條線還在處理中」，不送 EOI 它就不會放下一個進來。症狀就是「計時器只跳一下」。")


# ---------------------------------------------------------------- PIT 除頻
def f_pit():
    f = Fig("f-pit", 300, "PIT 裡的震盪器 1193182 Hz，channel 0 每個脈衝把計數器減一，從除數 11931 數到 0 就在 IRQ0 發一次訊號並重新載入，"
            "所以 IRQ0 是 1193182 除以 11931 約 100.007 Hz。除數是 16-bit，寫 0 代表 65536，最慢 18.2065 Hz。"
            "命令 0x34 展開是 channel 00、存取方式 11 先低後高、mode 010 rate generator、binary 0")
    f.labeled(20, 30, 200, 56, "震盪器", "1193182 Hz", role="dev")
    f.line(220, 58, 278, 58)
    f.labeled(280, 30, 240, 56, "channel 0：11931 → 0", "每個脈衝減 1，到 0 重新載入", role="dev")
    f.line(520, 58, 578, 58)
    f.labeled(580, 30, 300, 56, "IRQ0：100.0069 Hz", "1193182 ÷ 11931（整數除法）", role="dev")
    f.text(20, 112, "除數是 16-bit：寫 0 代表 65536 → 1193182 ÷ 65536 = 18.2065 Hz（DOS 時代每秒 18.2 次的計時器）", "s-sm")
    f.text(20, 148, "命令 0x34 = 0011 0100，寫到 port 0x43", "s-head")
    bits = [("00", "channel 0"), ("11", "先低 byte 再高 byte"), ("010", "mode 2：rate generator"), ("0", "binary")]
    x = 20
    for v, d in bits:
        w = 50 + len(v) * 20
        f.labeled(x, 160, w, 36, v, role="dev", title_cls="s-key")
        f.text(x + w / 2, 214, d, "s-sm", anchor="middle")
        x += w + 100
    f.text(20, 246, "接著對 port 0x40 寫兩次：11931 = 0x2E9B → 先 0x9B、再 0x2E（pit.c 第 59–61 行）", "s-key")
    f.text(20, 270, "這顆 1193182 Hz 的晶體來自 IBM PC：NTSC 電視的 14.31818 MHz 除以 12，省一顆零件。", "s-sm")
    return figure(f, "PIT 就是一個從除數往下數的計數器：除數越大，中斷越慢。要 100 Hz，就讓它每數 11931 下叫一次。")


# ---------------------------------------------------------------- volatile 為什麼沒差
def f_volatile():
    f = Fig("f-volatile", 280, "左：目前的寫法，主迴圈每一圈 call pit_ticks，pit_ticks 定義在 pit.c，編譯 kernel.c 時 gcc 看不到它的內容，"
            "只能每一圈都呼叫、真的去讀記憶體，所以拿掉 volatile 也照樣 PASS。右：如果 pit_ticks 被 inline，gcc 看得到迴圈裡沒人改 ticks，"
            "可能把讀取搬到迴圈外，只讀一次，迴圈就永遠等不到新值；目前迴圈裡的 hlt 是 basic asm，gcc 當成可能改到記憶體，擋住了這件事；volatile 才是保證")
    f.text(20, 24, "現在：pit_ticks 在另一個 .c 檔", "s-head")
    f.labeled(20, 36, 380, 46, "kernel.c 主迴圈：hlt；t = pit_ticks();", "編譯 kernel.c 時看不到 pit_ticks 的內容", role="c", title_cls="s-mono")
    f.line(210, 82, 210, 110)
    f.labeled(20, 112, 380, 46, "call 8f40 <pit_ticks>", "objdump：每一圈都真的呼叫（0x80E1）", role="c", title_cls="s-key")
    f.line(210, 158, 210, 186)
    f.labeled(20, 188, 380, 40, "每一圈都重讀記憶體裡的 ticks", role="dev")
    f.text(20, 254, "拿掉 volatile：照樣 tick=100…500、PASS（實跑）", "s-sm")
    x = 480
    f.text(x, 24, "如果被 inline（static inline 或 -flto）", "s-head")
    f.labeled(x, 36, 400, 46, "迴圈裡直接讀 ticks", "gcc 看得到：迴圈裡沒有人寫它", role="c", dashed=True)
    f.line(x + 200, 82, x + 200, 110)
    f.labeled(x, 112, 400, 46, "可能把讀取搬到迴圈外，只讀一次", "存在暫存器裡", role="c", dashed=True)
    f.line(x + 200, 158, x + 200, 186)
    f.labeled(x, 188, 400, 40, "handler 改了記憶體，迴圈永遠看不到", role="dev", dashed=True)
    f.text(x, 254, "volatile：每次讀都要真的去讀記憶體", "s-sm")
    f.text(20, 274, "實測：只改成 inline 還是 PASS，因為 basic asm 的 hlt 逼 gcc 重讀；hlt 再改成 extended asm 才卡住。", "s-sm")
    return figure(f, "現在讓程式能動的是兩層巧合：跨檔的函式呼叫，以及迴圈裡 basic asm 的 <code>hlt</code>。兩個都變了（實測）程式就卡住，所以 <code>volatile</code> 仍然要加。")


# ---------------------------------------------------------------- IRQ 用 ret 返回
def f_irqret():
    f = Fig("f-irqret", 270, "主迴圈在 hlt，IF 等於 1。第一個 IRQ0 進來，interrupt gate 進門時把 IF 清成 0，handler 讓 ticks 變 1。"
            "iret 會把推上堆疊的 EFLAGS 彈回來，IF 恢復成 1，下一個 tick 進得來。ret 只彈 EIP，IF 停在 0，"
            "CPU 回到 hlt 之後再也沒有中斷能叫醒它：4 秒後 ticks 是 1、EFLAGS 是 0x93，bit 9 是 0")
    f.labeled(20, 40, 160, 50, "hlt（IF = 1）", "主迴圈等中斷", role="c", title_cls="s-key")
    f.line(180, 65, 218, 65)
    f.labeled(220, 40, 180, 50, "IRQ0 進門", "interrupt gate：IF ← 0", role="cpu")
    f.line(400, 65, 438, 65)
    f.labeled(440, 40, 150, 50, "ticks = 1", "handler", role="c", title_cls="s-key")
    f.path("M590,65 H620 V40 H648")
    f.path("M590,65 H620 V140 H648")
    f.labeled(650, 16, 230, 50, "iret：彈回 EFLAGS", "IF = 1 → 下一個 tick 進得來", role="asm", title_cls="s-key")
    f.labeled(650, 116, 230, 50, "ret：只彈 EIP", "IF 停在 0", role="asm", title_cls="s-key", dashed=True)
    f.line(765, 166, 765, 192)
    f.labeled(560, 194, 320, 44, "回到 hlt，再也沒有中斷叫醒它", "4 秒後 ticks = 1", role="cpu", dashed=True)
    f.text(20, 140, "monitor 讀到的 CPU：", "s-sm")
    f.text(20, 160, "EIP=000080e1 EFL=00000093 HLT=1", "s-key")
    f.text(20, 184, "0x93 = 1001 0011：bit 9（IF，0x200）是 0", "s-sm")
    f.text(20, 256, "這是 Step 6 的預告：那一章 IF 本來就是 0，ret 看不出差別。", "s-sm")
    return figure(f, "interrupt gate 進門時關掉 IF，只有 <code>iret</code> 會把它還回去。用 <code>ret</code> 返回，第一個中斷就是最後一個。")


# ---------------------------------------------------------------- 初始化順序與主迴圈
def f_main():
    f = Fig("f-main", 300, "kernel_main 的順序：IDT 與 32 個例外、PIC remap 並填 IDT 32 到 47、PIT 設好並開 IRQ0 的遮罩，全部完成才 sti。"
            "主迴圈：hlt 睡到有中斷，醒來讀一次 pit_ticks 存進 t，t 到了下一個整秒就印一行，再回去 hlt。"
            "handler 只做 ticks 加一，印字留給主迴圈")
    steps = [("idt_init、isr_install", "例外 0–31"), ("irq_install", "PIC remap、IDT 32–47、全部遮罩"),
             ("pit_init(100)", "除數 11931、開 IRQ0 的遮罩"), ("sti", "最後才打開總開關")]
    for i, (a, b) in enumerate(steps):
        x = 20 + i * 220
        f.labeled(x, 30, 200, 50, a, b, role="c", title_cls="s-key")
        if i < 3:
            f.line(x + 200, 55, x + 218, 55)
    f.text(20, 108, "任何一步沒完成就 sti：第一個 tick 就進到錯的地方（不 remap 的實驗印出 Double Fault）。", "s-sm")
    f.labeled(20, 160, 180, 46, "hlt", "睡到有中斷", role="c", title_cls="s-key")
    f.line(200, 183, 238, 183)
    f.labeled(240, 160, 220, 46, "t = pit_ticks()", "讀一次，比較和列印用同一個", role="c", title_cls="s-key")
    f.line(460, 183, 498, 183)
    f.labeled(500, 160, 200, 46, "滿 100 個 tick？", "是就印 tick=…", role="c")
    f.path("M600,206 V234 H110 V208")
    f.labeled(720, 160, 160, 46, "pit_irq0", "只做 ticks++", role="c", title_cls="s-key")
    f.raw('<path d="M800,160 V136 H110 V158" fill="none" stroke="var(--c-dev)" stroke-width="1.5" stroke-dasharray="4 3"/>')
    f.text(460, 150, "每 10 ms 叫醒 hlt 一次", "s-sm", anchor="middle")
    f.text(20, 268, "中斷記下事件、主迴圈慢慢處理：印字很慢，放在 handler 裡會拖住其他中斷。", "s-sm")
    f.text(20, 288, "Step 8 的鍵盤、Step 12 的 shell 都是這個分工（Linux 叫 top half / bottom half）。", "s-sm")
    return figure(f, "上排的順序是硬規矩，<code>sti</code> 一定在最後。下排的迴圈裡，handler 只負責「記下來」，其餘都是主迴圈的事。")


FIGS = {"f-poll": f_poll, "f-cascade": f_cascade, "f-icw": f_icw, "f-eoi": f_eoi, "f-pit": f_pit,
        "f-volatile": f_volatile, "f-irqret": f_irqret, "f-main": f_main}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
