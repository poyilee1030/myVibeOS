#!/usr/bin/env python3
"""寫作用：產生 Step 30 章裡的機制圖，寫進 docs/_build/src/step30.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step30.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step30.py f-ring     # 只印一張

這一章的顏色：紫（c）= 驅動（CPU），綠（dev）= 網卡，藍綠（asm）= 兩邊共用的記憶體，橘（bios）= 中斷、出錯的地方。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step30.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_trip():
    f = Fig("f-trip", 330, "一個封包的來回。送：e1000_send 把封包抄進傳送環的緩衝區、推 tail，網卡自己讀走、放上線。"
            "收：網卡把回覆寫進接收環的緩衝區，拉 IRQ 11，handler 叫醒 receiver，receiver 呼叫 e1000_poll")
    f.labeled(20, 40, 170, 52, "e1000_send", sub="抄進去、推 tail", role="c", title_cls="s-key")
    f.labeled(250, 40, 170, 52, "傳送環", sub="8 格", role="asm")
    f.labeled(480, 40, 170, 52, "網卡", sub="自己來讀", role="dev")
    f.labeled(710, 40, 170, 52, "QEMU 的網路", sub="10.0.2.2", role=None, dashed=True)
    for a, b in ((190, 248), (420, 478), (650, 708)):
        f.line(a, 66, b, 66)
    f.line(795, 92, 795, 128)
    f.labeled(710, 130, 170, 52, "回覆，64 bytes", role=None, dashed=True)
    f.line(710, 156, 652, 156)
    f.labeled(480, 130, 170, 52, "網卡", sub="自己寫進去", role="dev")
    f.line(480, 156, 422, 156)
    f.labeled(250, 130, 170, 52, "接收環", sub="32 格", role="asm")
    f.line(565, 182, 565, 218)
    f.labeled(480, 220, 170, 52, "IRQ 11", sub="拉著線不放", role="bios", title_cls="s-key")
    f.line(480, 246, 422, 246)
    f.labeled(250, 220, 170, 52, "e1000_irq", sub="讀 ICR、叫醒", role="c", title_cls="s-key")
    f.line(250, 246, 192, 246)
    f.labeled(20, 220, 170, 52, "receiver 醒來", sub="e1000_poll", role="c")
    f.path("M105,220 L105,156 L248,156")
    f.text(20, 306, "CPU 只碰自己這一側：抄進緩衝區、推一個數字、被叫醒之後去看。搬上線、搬下線的都是網卡。", "s-sm")
    return figure(f, "這一章的圖：紫色是驅動、綠色是網卡、藍綠是兩邊共用的記憶體、橘色是中斷與出錯的地方。")


def f_dma():
    f = Fig("f-dma", 250, "PIO 與 DMA 的差別。硬碟：CPU 用 insw 一個 word 一個 word 搬，256 次。網卡：CPU 只說緩衝區在哪裡，網卡自己寫進記憶體，寫完才中斷")
    lane(f, 12, 92, "Step 22 的硬碟（PIO）：CPU 搬")
    f.labeled(30, 42, 150, 48, "硬碟", role="dev")
    f.line(180, 66, 288, 66)
    f.labeled(290, 42, 260, 48, "CPU：rep insw，256 次", role="c")
    f.line(550, 66, 658, 66)
    f.labeled(660, 42, 210, 48, "記憶體", role="asm")
    lane(f, 118, 92, "這一步的網卡（DMA）：裝置自己搬")
    f.labeled(30, 148, 150, 48, "網卡", role="dev")
    f.line(180, 172, 658, 172)
    f.labeled(660, 148, 210, 48, "記憶體", role="asm")
    f.ctext(420, 164, "CPU 這段時間在跑別的程式", "s-sm")
    f.text(20, 236, "代價：網卡拿到了「直接改記憶體」的權力。給錯一個位址，它就蓋掉那裡的東西，頁表擋不住它。", "s-sm")
    return figure(f, "少了中間那一站。")


def f_map():
    f = Fig("f-map", 300, "BAR0 的映射。實體位址 0xfeb80000 起的 128 KB，映射到虛擬位址 0xf0000000 起的 32 頁，可寫、不快取。kernel 區裡它排在 heap 的後面")
    f.text(30, 26, "kernel 看到的虛擬位址", "s-head")
    rows = [("0x00000000", "一對一映射，4 MB", "c"), ("0x40000000", "使用者區", None), ("0xe0000000", "kernel heap，最多 4 MB", "c"), ("0xf0000000", "網卡的暫存器，32 頁", "dev")]
    for i, (a, t, r) in enumerate(rows):
        y = 40 + i * 50
        f.text(30, y + 25, a, "s-key")
        f.labeled(140, y, 250, 42, t, role=r, dashed=r is None)
    f.text(620, 26, "實體位址", "s-head")
    f.labeled(620, 40, 250, 42, "RAM，128 MB", role="asm")
    f.labeled(620, 190, 250, 42, "0xfeb80000：網卡的 BAR0", role="dev")
    f.line(390, 211, 618, 211)
    f.ctext(504, 202, "可寫、不快取（PCD）", "s-key")
    f.text(30, 262, "新的 page table 會補進每一個行程的 page directory（Step 17 的 share_kernel_pde），", "s-sm")
    f.text(30, 282, "所以不管現在是誰的位址空間，中斷來了都碰得到網卡。", "s-sm")
    return figure(f, "上一步的 #PF，這裡補上映射。")


def f_cache():
    f = Fig("f-cache", 250, "暫存器為什麼不能快取。第一次讀 ICR 得到 0x80，放進快取；網卡之後又收到封包，暫存器變了，CPU 讀到的還是快取裡的舊值，而且網卡不知道有人讀過")
    lane(f, 12, 92, "可以快取（一般的記憶體）")
    f.labeled(30, 42, 180, 48, "CPU 第二次讀 ICR", role="c")
    f.line(210, 66, 268, 66)
    f.labeled(270, 42, 220, 48, "快取：上次的 0x80", role="bios")
    f.labeled(600, 42, 270, 48, "網卡：不知道有人來讀", role="dev", dashed=True)
    lane(f, 118, 92, "不快取（PCD = 1）")
    f.labeled(30, 148, 180, 48, "CPU 第二次讀 ICR", role="c")
    f.line(210, 172, 598, 172)
    f.labeled(600, 148, 270, 48, "網卡：交出新的值，放開中斷線", role="dev")
    f.text(20, 236, "讀暫存器本身就有作用，所以每一次都要真的走到網卡。編譯器那一關用 volatile，CPU 這一關用 PCD。", "s-sm")
    return figure(f, "兩道關卡：編譯器不能省，CPU 也不能省。")


def f_phys():
    f = Fig("f-phys", 280, "為什麼不能用 kmalloc。heap 裡虛擬位址相鄰的兩頁，實體上可能在不同的地方；網卡不查頁表，照著位址直接寫。pmm_alloc_frame 給的頁框在一對一映射裡，虛擬等於實體")
    lane(f, 12, 112, "kmalloc 給的：兩種位址不一樣")
    f.labeled(30, 40, 200, 34, "0xe0000000", role="c", title_cls="s-key")
    f.labeled(30, 80, 200, 34, "0xe0001000", role="c", title_cls="s-key")
    f.labeled(420, 40, 200, 34, "0x00106000", role="asm", title_cls="s-key")
    f.labeled(660, 80, 200, 34, "0x00108000", role="asm", title_cls="s-key")
    f.line(230, 57, 418, 57)
    f.line(230, 97, 658, 97)
    f.text(252, 50, "頁表翻譯", "s-sm")
    lane(f, 138, 80, "pmm_alloc_frame 給的：一樣")
    f.labeled(30, 166, 200, 40, "0x00130000", role="c", title_cls="s-key")
    f.line(230, 186, 418, 186)
    f.labeled(420, 166, 200, 40, "0x00130000", role="asm", title_cls="s-key")
    f.text(252, 179, "4 MB 以內", "s-sm")
    f.text(20, 244, "網卡拿到 0xe0000000，會真的去找實體位址 0xe0000000：那裡沒有記憶體，封包就不見了。", "s-sm")
    f.text(20, 266, "跨頁的緩衝區更糟：虛擬相鄰的兩頁，中間隔著 0x107000（Step 11 的實測），後半個封包會寫到它上面。", "s-sm")
    return figure(f, "描述符裡的每一個位址都要是實體位址。")


def f_desc():
    f = Fig("f-desc", 290, "描述符的格式，各 16 bytes。接收：緩衝區位址 8 bytes、長度、檢查和、狀態、錯誤、special。傳送：緩衝區位址、長度、cso、命令、狀態、css、special。驅動寫位址與命令，網卡寫長度與狀態")
    def row(y, name, cells):
        f.text(20, y - 8, name, "s-head")
        x = 20
        for n, t, s, r in cells:
            w = 53.75 * n
            f.labeled(x, y, w - 3, 58, t, sub=s, role=r, dashed=r is None)
            x += w
    row(40, "接收：驅動給位址，網卡填結果", [(8, "緩衝區的實體位址", "驅動寫", "c"), (2, "長度", "網卡寫", "dev"), (2, "檢查和", "不看", None), (1, "狀態", "DD", "dev"), (1, "錯誤", "網卡", "dev"), (2, "special", "不用", None)])
    row(146, "傳送：驅動全部填好，網卡只寫 DD", [(8, "緩衝區的實體位址", "驅動寫", "c"), (2, "長度", "驅動寫", "c"), (1, "cso", "不用", None), (1, "命令", "驅動", "c"), (1, "狀態", "DD", "dev"), (1, "css", "不用", None), (2, "special", "不用", None)])
    f.text(20, 238, "DD（descriptor done）是交接的記號：1 = 網卡做完了，這一格是驅動的；0 = 還在網卡手上。", "s-sm")
    f.text(20, 260, "格式是硬體規定的，差一個 byte 就全錯，所以結構加 packed。", "s-sm")
    f.text(20, 280, "圖上的寬度就是真的比例：位址佔了一半。", "s-sm")
    return figure(f, "一格描述符 = 一張交貨單。")


def ring(f, x0, y, n, own, head=None, tail=None, w=26, gap=1):
    for i in range(n):
        x = x0 + i * (w + gap)
        r = own(i)
        f.box(x, y, w, 40, role=r, rx=3, dashed=r is None)
        if i in (0, n - 1) or n <= 8:
            f.ctext(x + w / 2, y + 25, str(i), "s-mono")
    for lab, i, up in ((("head", head, True)), (("tail", tail, False))):
        if i is not None:
            x = x0 + i * (w + gap) + w / 2
            if up:
                f.line(x, y - 22, x, y - 3)
                f.ctext(x, y - 27, lab, "s-key")
            else:
                f.line(x, y + 62, x, y + 43)
                f.ctext(x, y + 76, lab, "s-key")


def f_ring():
    f = Fig("f-ring", 420, "接收環 32 格的三個時刻。剛架好：head 在 0、tail 在 31，0 到 30 是網卡的。收了 3 個：head 到 3，0 到 2 是驅動的。處理完還回去：tail 到 2，31、0、1 又是網卡的")
    f.text(20, 30, "① 剛架好：31 格都給網卡，第 31 格留著", "s-head")
    ring(f, 20, 84, 32, lambda i: "dev" if i < 31 else None, 0, 31)
    f.text(20, 184, "② 收到 3 個：網卡推 head，0 到 2 是驅動的了", "s-head")
    ring(f, 20, 238, 32, lambda i: "c" if i < 3 else ("dev" if i < 31 else None), 3, 31)
    f.text(160, 336, "③ 處理完，一次還三格：tail 從 31 推到 2（繞過去了），現在留著的是第 2 格", "s-head")
    ring(f, 20, 352, 32, lambda i: None if i == 2 else "dev", None, None)
    x = 20 + 2 * 27 + 13
    f.line(x, 412, x, 395)
    f.text(x + 10, 412, "tail = 2，head 還是 3", "s-key")
    return figure(f, "綠色是網卡的、紫色是等驅動處理的、虛線是永遠留著的那一格。兩個數字，誰都不用等誰。")


def f_full():
    f = Fig("f-full", 270, "為什麼要留一格。8 格的環，head 等於 tail 有兩種可能：全部給網卡了，或一格都沒給。規則選了後者，所以最多只能給 7 格")
    f.text(20, 26, "head = tail，網卡怎麼想？", "s-head")
    ring(f, 30, 84, 8, lambda i: None, 0, 0, w=44, gap=4)
    f.text(440, 98, "一格都沒有給我：先不收（硬體的規則）", "s-lbl")
    f.text(440, 122, "驅動如果以為「我全部給你了」，兩邊就一起等下去", "s-sm")
    ring(f, 30, 204, 8, lambda i: "dev" if i < 7 else None, None, None, w=44, gap=4)
    f.text(440, 218, "給 7 格、留 1 格：tail 永遠追不上 head", "s-lbl")
    f.text(440, 240, "傳送環也一樣：8 格最多同時排 7 個", "s-sm")
    return figure(f, "兩個數字相等只能有一個意思，所以犧牲一格。")


def f_batch():
    f = Fig("f-batch", 300, "還格子的兩種方式，後面有 29 個封包排著。一格一格還：推一次 tail，網卡只有一格可用，1 個進來、28 個被丟掉。一批還：推一次 tail，31 格可用，29 個全部進來")
    lane(f, 12, 112, "處理一格就推一次 tail：實測收 32、丟 28")
    f.labeled(30, 46, 200, 56, "還 1 格", sub="網卡有 1 格可用", role="c")
    f.line(230, 74, 298, 74)
    f.labeled(300, 46, 260, 56, "排著的 29 個一起過來", role="dev")
    f.line(560, 74, 628, 74)
    f.labeled(630, 46, 240, 56, "1 個進來，28 個丟掉", sub="網卡的 MPC 數到 28", role="bios")
    lane(f, 138, 112, "整批處理完才推一次：實測收 60、丟 0")
    f.labeled(30, 172, 200, 56, "一次還 31 格", sub="網卡有 31 格可用", role="c")
    f.line(230, 200, 298, 200)
    f.labeled(300, 172, 260, 56, "排著的 29 個一起過來", role="dev")
    f.line(560, 200, 628, 200)
    f.labeled(630, 172, 240, 56, "29 個都進來", role="c")
    f.text(20, 278, "真的網路線上，封包也不會排隊等你：格子空出來的速度，要追得上封包來的速度。", "s-sm")
    return figure(f, "同樣的工作，少推幾次 tail，反而一個都不掉。")


def f_order():
    f = Fig("f-order", 220, "送一個封包的順序：抄內容進緩衝區、填描述符、最後才推 tail。推 tail 之後網卡馬上就來讀，順序反了會讀到舊的內容")
    steps = [("看下一格的 DD", "環滿了嗎", "c"), ("抄進緩衝區", "42 bytes", "asm"), ("填描述符", "長度、命令、DD = 0", "asm"), ("推 tail", "交給你了", "bios"), ("網卡讀走", "寫 DD = 1", "dev")]
    for i, (a, b, r) in enumerate(steps):
        x = 20 + i * 174
        f.labeled(x, 40, 150, 60, a, sub=b, role=r)
        if i:
            f.line(x - 24, 70, x - 2, 70)
    f.raw('<line x1="531" y1="24" x2="531" y2="116" stroke="var(--amber)" stroke-width="2" stroke-dasharray="6 4"/>')
    f.ctext(531, 136, "這條線的左邊要先全部寫進記憶體", "s-key")
    f.text(20, 172, "x86 的 CPU 不會把前面的寫入排到這一筆後面，會調換的是編譯器：before_tail() 就是叫它不准跨過這條線。", "s-sm")
    f.text(20, 196, "在 QEMU 裡網卡真的「馬上」來讀：寫 tail 那條指令還沒做完，封包已經送出去了。", "s-sm")
    return figure(f, "推 tail 是交貨，交貨之後就不能再改。")


def f_level():
    f = Fig("f-level", 300, "電位觸發的中斷。網卡收到封包，把線拉高；CPU 進 handler；讀 ICR，線放下；送 EOI，回去跑原本的程式。沒讀 ICR 的話線還是高的，EOI 一送又馬上進來")
    f.text(20, 30, "有讀 ICR", "s-head")
    f.path("M120,80 L240,80 L240,44 L470,44 L470,80 L870,80", arrow=False)
    f.text(24, 78, "IRQ 11 的線", "s-sm")
    f.labeled(250, 92, 100, 36, "進 handler", role="bios")
    f.labeled(420, 92, 110, 36, "讀 ICR", role="c")
    f.labeled(560, 92, 90, 36, "EOI", role="c")
    f.labeled(680, 92, 190, 36, "回原本的程式", role="dev")
    f.text(246, 38, "收到封包", "s-sm")
    f.text(478, 60, "放下", "s-sm")
    f.text(20, 170, "沒讀 ICR", "s-head")
    f.path("M120,220 L240,220 L240,184 L870,184", arrow=False)
    f.text(24, 218, "IRQ 11 的線", "s-sm")
    for i in range(4):
        f.labeled(250 + i * 156, 232, 80, 36, "handler", role="bios")
        f.labeled(334 + i * 156, 232, 62, 36, "EOI", role="c")
    f.text(246, 178, "一直是高的", "s-sm")
    f.text(20, 292, "鍵盤與計時器是邊緣觸發：線變高的那一下才算。電位觸發可以好幾個裝置共用一條線，一個都不會漏。", "s-sm")
    return figure(f, "它不是「叫你一次」，是「按著電鈴不放」。")


def f_wake():
    f = Fig("f-wake", 300, "收封包的分工。中斷 handler 只讀 ICR 與叫醒；處理封包的是 receiver 這個 task，開著中斷跑。睡著之前要關中斷再看一次環")
    lane(f, 12, 86, "在中斷裡：關著中斷，越短越好")
    f.labeled(30, 40, 190, 46, "讀 ICR", role="bios")
    f.line(220, 63, 278, 63)
    f.labeled(280, 40, 240, 46, "wake_all(&e1000_rxq)", role="bios", title_cls="s-key")
    f.line(520, 63, 578, 63)
    f.labeled(580, 40, 200, 46, "EOI，換 task", role="c")
    lane(f, 112, 86, "receiver：一個普通的 kernel thread，開著中斷跑")
    f.labeled(30, 140, 190, 46, "睡在 e1000_rxq", role=None, dashed=True)
    f.line(220, 163, 278, 163)
    f.labeled(280, 140, 240, 46, "e1000_poll：整批處理", role="c")
    f.line(520, 163, 578, 163)
    f.labeled(580, 140, 200, 46, "還格子，再睡", role="c")
    f.path("M680,86 L680,105 L20,105 L20,163 L28,163")
    f.text(20, 226, "睡之前：關中斷 → 環裡有嗎？→ 沒有才睡。這三步是一件事（Step 25 的 lost wakeup）。", "s-sm")
    f.text(20, 250, "醒來是「可能有」，不是「一定有」：所以外面是 while。", "s-sm")
    f.text(20, 274, "一次中斷可能對應好幾個封包，一次 poll 就全部拿完。", "s-sm")
    return figure(f, "中斷負責叫人，事情由被叫醒的人做。")


def f_first():
    f = Fig("f-first", 210, "第一個回覆為什麼要等將近一秒。寫 RCTL 之後 QEMU 有一秒鐘不交封包；回覆早就到了，排在那裡，一秒之後才交。之後 100 次來回一共約 500 毫秒")
    f.raw('<line x1="60" y1="96" x2="870" y2="96" stroke="var(--muted)" stroke-width="2"/>')
    f.box(80, 80, 430, 32, role="bios", rx=3)
    f.ctext(295, 101, "QEMU：接收剛打開，先等 1 秒", "s-lbl")
    f.box(516, 80, 210, 32, role="dev", rx=3)
    f.ctext(621, 101, "100 次來回，約 500 ms", "s-lbl")
    for x, t in ((80, "寫 RCTL"), (510, "交出第一個")):
        f.line(x, 56, x, 78)
        if t:
            f.ctext(x + (4 if x < 100 else 0), 48, t, "s-key")
    f.line(106, 136, 106, 114)
    f.text(98, 152, "送出詢問，回覆其實馬上就到了", "s-sm")
    f.text(20, 190, "所以逾時不能設得比 1 秒短。真的網卡也要時間：剛插上線，兩邊要先談好速度。", "s-sm")
    return figure(f, "ROADMAP 是從原始碼讀到這件事的，這裡量到了：980 毫秒。")


def f_frames():
    f = Fig("f-frames", 230, "22 個頁框的用途。1 張 page table 給 0xf0000000 那一區；1 個頁框放兩個環，接收環 512 bytes、傳送環 128 bytes；20 個頁框放 40 個 2048 bytes 的緩衝區")
    f.labeled(20, 30, 120, 60, "1 個", sub="page table", role="c")
    f.labeled(160, 30, 180, 60, "1 個：兩個環", sub="512 + 128 bytes", role="asm")
    f.text(360, 24, "20 個：緩衝區，每個頁框兩格", "s-head")
    for i in range(20):
        x, y = 360 + (i % 10) * 52, 32 + (i // 10) * 32
        f.box(x, y, 23, 26, role="dev" if i < 16 else "c", rx=2)
        f.box(x + 24, y, 23, 26, role="dev" if i < 16 else "c", rx=2)
    f.text(360, 114, "綠：接收 32 格　紫：傳送 8 格", "s-sm")
    f.text(20, 150, "一格 2048 bytes，放得下最大的 Ethernet 封包（1514 bytes），而且不會跨頁。", "s-sm")
    f.text(20, 174, "環的長度要是 128 bytes 的倍數，也就是 8 格的倍數；32 與 8 都是。", "s-sm")
    f.text(20, 198, "這些頁框從開機起就一直被佔著，不會還：網卡隨時可能寫進來。", "s-sm")
    return figure(f, "開機測試算過：不多不少 22 個。")


FIGS = [f_trip, f_dma, f_map, f_cache, f_phys, f_desc, f_ring, f_full, f_order, f_batch, f_level, f_wake, f_first, f_frames]

if __name__ == "__main__":
    figs = {fn.__name__.replace("_", "-"): fn() for fn in FIGS}
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
