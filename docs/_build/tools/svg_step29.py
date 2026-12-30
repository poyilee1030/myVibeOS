#!/usr/bin/env python3
"""寫作用：產生 Step 29 章裡的機制圖，寫進 docs/_build/src/step29.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step29.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step29.py f-bus      # 只印一張

這一章的顏色：紫（c）= kernel，綠（dev）= PCI 裝置，橘（bios）= BIOS 寫好的東西、出錯的地方，藍綠（asm）= port 與位址。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step29.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def bits(f, y, h, fields, x0=20, w=860, total=32):
    """fields：(幾個位元, 名稱, 值, 角色)，由高位到低位"""
    x, hi = x0, total - 1
    for n, name, val, role in fields:
        ww = w * n / total
        f.box(x, y, ww, h, role=role, rx=3)
        f.ctext(x + ww / 2, y + h / 2 + 4, val, "s-key")
        f.ctext(x + ww / 2, y - 8, str(hi) if n == 1 else f"{hi}–{hi - n + 1}", "s-mono")
        if name:
            f.ctext(x + ww / 2, y + h + 17, name, "s-sm")
        x += ww
        hi -= n


def f_bus():
    f = Fig("f-bus", 330, "這台機器的 PCI 匯流排 0。CPU 經過 host bridge 接到匯流排，上面有 00:00.0 host bridge 自己、00:01 的三個功能、00:02.0 顯示卡、00:03.0 網卡，其餘的位置是空的")
    f.labeled(30, 24, 180, 52, "CPU", sub="跑 kernel 的 pci.c", role="c")
    f.labeled(300, 24, 300, 52, "00:00.0 host bridge", sub="8086:1237，CPU 這邊與匯流排之間的門", role="dev")
    f.line(210, 50, 298, 50)
    f.text(222, 42, "0xCF8", "s-mono")
    f.raw('<line x1="30" y1="120" x2="870" y2="120" stroke="var(--amber)" stroke-width="3"/>')
    f.text(640, 108, "PCI 匯流排 0（32 個位置）", "s-head")
    f.line(450, 76, 450, 118, arrow=False)
    for x, w in ((30, 330), (380, 150), (550, 180), (750, 120)):
        f.line(x + w / 2, 120, x + w / 2, 150, arrow=False)
    f.box(30, 150, 330, 134, rx=6)
    f.text(42, 170, "裝置 1：一塊晶片，三個功能", "s-head")
    for i, (a, b) in enumerate((("00:01.0", "ISA 橋"), ("00:01.1", "硬碟"), ("00:01.3", "電源"))):
        f.labeled(42 + i * 104, 184, 98, 60, a, sub=b, role="dev", title_cls="s-key")
    f.text(42, 268, "鍵盤、PIT、PIC 都在 ISA 橋後面", "s-sm")
    f.labeled(380, 150, 150, 94, "00:02.0", sub="顯示卡", role="dev", title_cls="s-key")
    f.labeled(550, 150, 180, 94, "00:03.0", sub="網卡 e1000", role="dev", title_cls="s-key")
    f.labeled(750, 150, 120, 94, "4 – 31", sub="空的", dashed=True)
    f.text(20, 314, "Step 22 的硬碟其實就是 00:01.1：那時把 0x1F0 寫死，沒有問過它在哪裡。", "s-sm")
    return figure(f, "這一章的圖：紫色是 kernel、綠色是裝置、藍綠是 port 與位址、橘色是 BIOS 寫好的東西與出錯的地方。")


def f_before():
    f = Fig("f-before", 216, "兩種找到裝置的方法。以前：位址寫死在程式裡，鍵盤 0x60、硬碟 0x1F0。PCI：BIOS 開機時分配位址，寫進裝置的設定空間，驅動來讀")
    lane(f, 12, 80, "PC 的老裝置：大家約好的位址")
    f.labeled(30, 38, 220, 42, "程式寫死 0x60、0x1F0", role="c")
    f.line(250, 59, 358, 59)
    f.labeled(360, 38, 220, 42, "鍵盤、硬碟", role="dev")
    f.text(600, 64, "插第二張一樣的卡就撞在一起", "s-sm")
    lane(f, 104, 80, "PCI：BIOS 分配，寫在裝置身上")
    f.labeled(30, 130, 220, 42, "BIOS：你用 0xFEB80000", role="bios")
    f.line(250, 151, 358, 151)
    f.labeled(360, 130, 220, 42, "裝置的設定空間", role="dev")
    f.line(690, 151, 582, 151)
    f.labeled(692, 130, 180, 42, "驅動來讀", role="c")
    f.text(20, 206, "所以驅動的第一步永遠是「你在嗎、你的暫存器放哪裡、你用哪條中斷線」。", "s-sm")
    return figure(f, "位址不再寫在程式裡，寫在裝置上。")


def f_addr():
    f = Fig("f-addr", 190, "寫進 0xCF8 的 32 位元。讀 00:03.0 的 BAR0：bit 31 是 1，匯流排 0，裝置 3，功能 0，位移 0x10，合起來是 0x80001810")
    f.text(20, 24, "例：00:03.0 的 BAR0（位移 0x10）", "s-head")
    bits(f, 58, 46, [(1, "enable", "1", "bios"), (7, "保留", "0000000", None), (8, "匯流排", "00000000", "asm"), (5, "裝置", "00011", "asm"),
                     (3, "功能", "000", "asm"), (6, "位移 / 4", "000100", "asm"), (2, "0", "00", None)])
    f.text(20, 158, "= 0x80001810", "s-key")
    f.text(130, 158, "最低兩位固定是 0：一次拿 4 個 byte，位移一定是 4 的倍數。", "s-sm")
    f.text(20, 180, "忘了 bit 31 的話，這就只是一個普通的 port，設定空間不會理你。", "s-sm")
    return figure(f, "四個號碼排進一個 32 位元的數字。")


def f_two():
    f = Fig("f-two", 250, "讀設定空間要兩步：先把位址寫進 0xCF8，再從 0xCFC 讀。如果兩步之間被中斷、別人也寫了 0xCF8，讀到的就是別人要的東西。所以兩步之間關中斷")
    lane(f, 12, 86, "關著中斷：兩步是一件事")
    f.labeled(30, 40, 250, 46, "outl(0xCF8, 我要 00:03.0)", role="c", title_cls="s-key")
    f.line(280, 63, 338, 63)
    f.labeled(340, 40, 200, 46, "inl(0xCFC)", role="c", title_cls="s-key")
    f.line(540, 63, 598, 63)
    f.labeled(600, 40, 270, 46, "00:03.0 的內容", role="dev")
    lane(f, 112, 100, "沒關中斷：中間被插隊")
    f.labeled(30, 140, 250, 46, "outl(0xCF8, 我要 00:03.0)", role="c", title_cls="s-key")
    f.line(280, 163, 298, 163)
    f.labeled(300, 140, 240, 46, "別人：outl(0xCF8, 00:02.0)", role="bios", title_cls="s-key")
    f.line(540, 163, 558, 163)
    f.labeled(560, 140, 120, 46, "inl(0xCFC)", role="c", title_cls="s-key")
    f.line(680, 163, 698, 163)
    f.labeled(700, 140, 170, 46, "00:02.0 的內容", role="bios")
    f.text(20, 236, "0xCF8 只有一個，大家共用。這和 Step 25 的 sec_buf 是同一種問題，只是東西在晶片裡。", "s-sm")
    return figure(f, "兩步的介面，中間不能放手。")


def f_space():
    f = Fig("f-space", 360, "設定空間的前 64 個 byte，每列 16 個 byte。用到的欄位：vendor、device、command、status、class、header type、BAR0 到 BAR5、中斷線與中斷腳")
    cols = [180 * i + 150 for i in range(4)]
    for i, x in enumerate(cols):
        f.ctext(x + 86, 24, f"+0x{i * 4:X}", "s-mono")
    rows = [
        ("0x00", [("device | vendor", "它是誰", "dev"), ("status | command", "開關", "dev"), ("class | revision", "哪一類", "dev"), ("header type…", "幾個功能", "dev")]),
        ("0x10", [("BAR0", "暫存器放哪裡", "bios"), ("BAR1", "", "bios"), ("BAR2", "", "bios"), ("BAR3", "", "bios")]),
        ("0x20", [("BAR4", "", "bios"), ("BAR5", "", "bios"), ("", "", None), ("subsystem", "", None)]),
        ("0x30", [("擴充 ROM", "", None), ("", "", None), ("", "", None), ("中斷腳 | 中斷線", "哪一條 IRQ", "bios")]),
    ]
    for r, (off, cells) in enumerate(rows):
        y = 36 + r * 64
        f.text(90, y + 32, off, "s-mono")
        for i, (t, s, role) in enumerate(cells):
            if t:
                f.labeled(cols[i], y, 172, 54, t, sub=s or None, role=role, title_cls="s-lbl", dashed=role is None)
            else:
                f.box(cols[i], y, 172, 54, dashed=True)
    f.text(20, 316, "綠色是廠商燒進去的（command 例外，那是給人寫的），橘色是 BIOS 開機時填的。", "s-sm")
    f.text(20, 340, "整個設定空間 256 bytes，後面 192 bytes 由各家自己用，這一章不看。", "s-sm")
    return figure(f, "裝置的名片。這一章讀的只有標了字的六格。")


def f_scan():
    f = Fig("f-scan", 250, "掃描 32 個位置。位置 0 到 3 有回應，其餘讀到 0xFFFFFFFF")
    ids = {0: "1237", 1: "7000", 2: "1111", 3: "100e"}
    for i in range(32):
        x, y = 20 + (i % 16) * 54, 30 + (i // 16) * 76
        f.ctext(x + 24, y - 6, str(i), "s-mono")
        if i in ids:
            f.labeled(x, y, 48, 46, ids[i], role="dev", title_cls="s-key")
        else:
            f.box(x, y, 48, 46, dashed=True)
            f.ctext(x + 24, y + 27, "ffff", "s-mono")
    f.text(20, 188, "沒有人回應的時候，讀到的每個位元都是 1。", "s-sm")
    f.text(20, 210, "0xFFFF 沒有發給任何廠商，所以「vendor 是 0xFFFF」就是「這裡是空的」，不會認錯。", "s-sm")
    f.text(20, 232, "問 32 次、每次兩個 port，一眨眼就做完，所以不用記「哪裡可能有」。", "s-sm")
    return figure(f, "不用猜，每一格都問。")


def f_multi():
    f = Fig("f-multi", 290, "多功能裝置。功能 0 的標頭類型 bit 7 是 1，才繼續問功能 1 到 7：00:01 有 0、1、3 三個；bit 7 是 0 的 00:03 只有功能 0")
    lane(f, 12, 112, "00:01 的標頭類型 = 0x80：bit 7 是 1，往下問")
    names = ["ISA 橋", "硬碟", "—", "電源", "—", "—", "—", "—"]
    for i, n in enumerate(names):
        f.labeled(30 + i * 106, 44, 98, 60, f"功能 {i}", sub=n, role="dev" if n != "—" else None, dashed=n == "—")
    lane(f, 138, 112, "00:03 的標頭類型 = 0x00：只有功能 0")
    f.labeled(30, 170, 98, 60, "功能 0", sub="網卡", role="dev")
    f.labeled(136, 170, 734, 60, "不問", sub="有些只有一個功能的裝置不看功能號碼，問 8 次會答 8 次一樣的東西", dashed=True)
    f.text(20, 274, "號碼可以跳：00:01.2 是空的，00:01.3 還是有東西。所以要問到 7，不能遇到空的就停。", "s-sm")
    return figure(f, "先看一個位元，再決定要不要往下問。")


def f_bar():
    f = Fig("f-bar", 330, "三個真的讀到的 BAR。網卡 BAR0 是 0xfeb80000，低 4 位是 0，記憶體。網卡 BAR1 是 0x0000c001，bit 0 是 1，I/O port 0xc000。顯示卡 BAR0 是 0xfd000008，bit 3 是 1，可以預先讀取的記憶體")
    rows = [("網卡 BAR0", "0xfeb8000", "0000", "記憶體，位址 0xfeb80000", "dev"),
            ("網卡 BAR1", "0x0000c00", "0001", "bit 0 = 1：I/O port 0xc000", "asm"),
            ("顯示卡 BAR0", "0xfd00000", "1000", "bit 3 = 1：可以預先讀的記憶體，位址 0xfd000000", "dev")]
    f.ctext(275, 26, "位址", "s-head")
    f.ctext(425, 26, "低 4 位：旗標", "s-head")
    for i, (n, hi, lo, t, role) in enumerate(rows):
        y = 40 + i * 66
        f.text(20, y + 30, n, "s-lbl")
        f.labeled(180, y, 190, 48, hi, role=role, title_cls="s-key")
        f.labeled(370, y, 110, 48, lo, role="bios", title_cls="s-key")
        f.text(500, y + 30, t, "s-sm")
    f.text(20, 262, "旗標沒去掉就當位址用：網卡 BAR0 看不出來，因為它的旗標剛好全是 0。", "s-sm")
    f.text(20, 284, "換成顯示卡，每一個位址都會差 8；拿到 I/O 的 BAR 還當成記憶體，就是完全不同的地方。", "s-sm")
    f.text(20, 310, "（bit 1–2 說位址是 32 還是 64 位元；這三個都是 32。）", "s-sm")
    return figure(f, "同一個欄位裡放了位址，也放了「這是哪一種位址」。")


def f_size():
    f = Fig("f-size", 250, "量 BAR 的大小：寫全部是 1，讀回 0xfffe0000，低 17 位是硬接的 0。取負數得到 0x20000，也就是 128 KB")
    lab = [("寫進去", "111111111111111", "11111111111111111", "0xffffffff"), ("讀回來", "111111111111111", "00000000000000000", "0xfffe0000")]
    for i, (n, a, b, h) in enumerate(lab):
        y = 34 + i * 66
        f.text(20, y + 28, n, "s-lbl")
        f.labeled(100, y, 300, 44, a, role="dev", title_cls="s-key")
        f.labeled(400, y, 340, 44, b, role="bios", title_cls="s-key")
        f.text(760, y + 28, h, "s-key")
    f.ctext(250, 24, "bit 31–17：可以改", "s-sm")
    f.ctext(570, 24, "bit 16–0：接死在 0", "s-sm")
    f.text(20, 182, "128 KB = 2 的 17 次方。佔這麼大的裝置，起點一定是 128 KB 的倍數，低 17 位不可能是別的，晶片乾脆不做。", "s-sm")
    f.text(20, 206, "-0xfffe0000 = 0x00020000 = 128 KB：取負數剛好就是大小。", "s-sm")
    f.text(20, 230, "所以沒有「大小」這個欄位：從哪些位元改不動，就看得出來。", "s-sm")
    return figure(f, "問大小的方法是看哪些位元不聽話。")


def f_order():
    f = Fig("f-order", 236, "量大小的六個步驟：讀 BAR、關掉記憶體回應、寫全 1、讀回來、放回原本的 BAR、打開記憶體回應。中間三步 BAR 裡是假的位址")
    steps = [("記下 BAR", None), ("關掉回應", "bios"), ("寫全 1", "bios"), ("讀回來", "bios"), ("放回 BAR", None), ("打開回應", None)]
    f.raw('<rect x="158" y="30" width="444" height="108" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(170, 50, "這段時間 BAR 是 0xffffffff，不能讓它回應", "s-head")
    for i, (t, r) in enumerate(steps):
        x = 20 + i * 146
        f.labeled(x, 66, 128, 52, t, role=r or "c")
        if i:
            f.line(x - 18, 92, x - 2, 92)
    f.text(20, 168, "不關的話，裝置會以為自己在 0xfffe0000 起的 128 KB：那裡有 BIOS 的 ROM（0xfffc0000 起）。", "s-sm")
    f.text(20, 192, "整段關著中斷。順序不能換：先放回位址，才打開回應。", "s-sm")
    f.text(20, 216, "開機測試做完再讀一次 BAR 與命令暫存器，要和量之前一模一樣。", "s-sm")
    return figure(f, "為了問一個問題，要先把東西弄壞再修好。")


def f_cmd():
    f = Fig("f-cmd", 256, "命令與狀態在同一個 32 位元字裡。下半部命令，寫什麼就是什麼；上半部狀態，寫 1 會清除。讀到 0x0103：I/O 與記憶體開著，bus master 沒開")
    f.labeled(20, 40, 420, 54, "狀態（bit 31–16）", sub="寫 1 = 清掉那一位；寫 0 = 不動", role="bios")
    f.labeled(440, 40, 440, 54, "命令（bit 15–0）", sub="寫什麼就是什麼", role="c")
    f.ctext(230, 28, "0x0000", "s-key")
    f.ctext(660, 28, "0x0103", "s-key")
    for i, (t, s, r) in enumerate((("bit 0 = 1", "回應 I/O port", "dev"), ("bit 1 = 1", "回應記憶體", "dev"), ("bit 2 = 0", "bus master 沒開", "bios"), ("bit 8 = 1", "回報錯誤", None))):
        f.labeled(440 + i * 111, 122, 105, 54, t, sub=s, role=r, title_cls="s-key", dashed=r is None)
    f.line(660, 94, 660, 120)
    f.text(20, 206, "pci_write 一次寫 32 位元，改命令就會順便寫到狀態：上半部填 0，就什麼都不會清掉。", "s-sm")
    f.text(20, 230, "BIOS 開了記憶體，沒開 bus master。下一步的網卡要自己讀寫記憶體，得先補上 bit 2。", "s-sm")
    return figure(f, "同一個字的兩半，寫入的規則不一樣。")


def f_three():
    f = Fig("f-three", 300, "三種地方。設定空間用匯流排、裝置、功能找，經過 0xCF8；I/O port 用 in、out；記憶體用一般的讀寫指令，經過分頁。網卡在三個地方都有東西")
    rows = [("設定空間", "0xCF8 / 0xCFC", "00:03.0 + 位移", "它是誰、放在哪裡", "asm"), ("I/O port", "in / out", "0xc000 – 0xc03f", "BAR1：這本書不用", "asm"),
            ("記憶體（MMIO）", "mov，經過分頁", "0xfeb80000 – 0xfeb9ffff", "BAR0：網卡的暫存器", "asm")]
    for x, t in ((20, "地方"), (230, "怎麼存取"), (430, "網卡的在哪裡"), (680, "放什麼")):
        f.text(x, 26, t, "s-head")
    for i, (a, b, c, d, r) in enumerate(rows):
        y = 40 + i * 62
        f.labeled(20, y, 190, 48, a, role="dev")
        f.labeled(230, y, 180, 48, b, role="c", title_cls="s-mono")
        f.labeled(430, y, 230, 48, c, role=r, title_cls="s-key")
        f.text(680, y + 29, d, "s-sm")
    f.text(20, 252, "前兩種不經過分頁，kernel 隨時能用。第三種是實體位址：分頁開著，沒有映射就 #PF。", "s-sm")
    f.text(20, 276, "所以設定空間永遠讀得到，它是找到另外兩個的起點。", "s-sm")
    return figure(f, "同一張網卡，三扇不同的門。")


def f_check():
    f = Fig("f-check", 250, "驗證的方法。kernel 印的清單在 serial.log；QEMU 的 info pci 在 serial.monitor.log；pci-check.py 在主機上比對兩份")
    f.labeled(20, 40, 210, 60, "kernel 的 pci_init", sub="它看到的", role="c")
    f.labeled(20, 140, 210, 60, "QEMU 的 info pci", sub="真的有的", role="dev")
    f.labeled(300, 40, 210, 60, "build/serial.log", role="asm", title_cls="s-mono")
    f.labeled(300, 140, 210, 60, "serial.monitor.log", role="asm", title_cls="s-mono")
    f.line(230, 70, 298, 70)
    f.line(230, 170, 298, 170)
    f.labeled(600, 86, 270, 68, "pci-check.py", sub="少一個、多一個、中斷線不同都不過", role="bios", title_cls="s-key")
    f.path("M510,70 L555,70 L555,110 L598,110")
    f.path("M510,170 L555,170 L555,130 L598,130")
    f.text(20, 236, "只看 kernel 的輸出，漏掉的裝置不會自己說「我漏了」。要有另一份從別的地方來的答案。", "s-sm")
    return figure(f, "期望檔說「應該印什麼」，這支腳本問「印的是不是真的」。")


FIGS = [f_before, f_bus, f_addr, f_two, f_space, f_scan, f_multi, f_bar, f_size, f_order, f_cmd, f_three, f_check]

if __name__ == "__main__":
    figs = {fn.__name__.replace("_", "-"): fn() for fn in FIGS}
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
