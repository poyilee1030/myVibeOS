#!/usr/bin/env python3
"""寫作用：產生 Step 1 章裡的機制圖，寫進 docs/_build/src/step01.body.html 的
<!--gen:圖id--> … <!--/gen:圖id--> 之間。改版面時改這裡重跑，不要手改座標。

用法：python3 docs/_build/tools/svg_step01.py          # 全部重寫進原稿
      python3 docs/_build/tools/svg_step01.py f-reset  # 只印一張到 stdout
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step01.body.html"


# ---------------------------------------------------------------- serial 少了最後的 !
def f_serial():
    f = Fig("f-serial", 250, "上排：程式依序對 Hello, OS! 和 \\r\\n 的每個字元呼叫 int 0x10，最後 cli、hlt。"
            "VGA 那一列每個字當場出現。serial 那一列在 cli 加 hlt 時停在 Hello, OS，最後的驚嘆號和換行留在 SeaBIOS 手上；"
            "改成 sti 加 hlt，計時器中斷進來之後剩下的字元才送出，serial 也完整")
    chars = ["H", "e", "l", "l", "o", ",", "空", "O", "S", "!", "\\r", "\\n"]
    x0, cw = 200, 40
    f.text(20, 44, "程式呼叫 int 0x10")
    for i, c in enumerate(chars):
        f.box(x0 + i * cw, 26, cw - 4, 28, role="asm", rx=3)
        f.ctext(x0 + i * cw + (cw - 4) / 2, 45, c, "s-key")
    f.labeled(x0 + 12 * cw + 6, 26, 140, 28, "halt：cli；hlt", role="asm", title_cls="s-sm")
    # VGA
    f.text(20, 104, "VGA 畫面")
    for i, c in enumerate(chars):
        f.box(x0 + i * cw, 86, cw - 4, 28, role="dev", rx=3)
        f.ctext(x0 + i * cw + (cw - 4) / 2, 105, c, "s-key")
    f.text(x0 + 12 * cw + 10, 105, "每個字當場寫進畫面", "s-sm")
    # serial, cli
    f.text(20, 160, "serial（cli；hlt）")
    for i, c in enumerate(chars):
        stuck = i >= 9
        f.box(x0 + i * cw, 142, cw - 4, 28, role=None if stuck else "bios", rx=3, dashed=stuck, faint=stuck)
        f.ctext(x0 + i * cw + (cw - 4) / 2, 161, c, "s-sm" if stuck else "s-key")
    f.text(x0 + 12 * cw + 10, 154, "等中斷才送出；", "s-sm")
    f.text(x0 + 12 * cw + 10, 170, "中斷關了，永遠不來", "s-sm")
    # serial, sti
    f.text(20, 216, "serial（sti；hlt）")
    for i, c in enumerate(chars):
        f.box(x0 + i * cw, 198, cw - 4, 28, role="bios", rx=3)
        f.ctext(x0 + i * cw + (cw - 4) / 2, 217, c, "s-key")
    f.text(x0 + 12 * cw + 10, 210, "計時器中斷一來，", "s-sm")
    f.text(x0 + 12 * cw + 10, 226, "剩下的字元送出", "s-sm")
    f.text(20, 244, "虛線格：已經交給 BIOS、還沒出現在 serial 的字元（從兩次實跑的差別推得，沒讀 SeaBIOS 原始碼）", "s-sm")
    return figure(f, "字其實都印了：VGA 是完整的一行。少掉的三個字元卡在 SeaBIOS 往 serial 鏡像的路上，要等一個中斷，而 <code>cli</code> 之後的 <code>hlt</code> 不會再有中斷。")


# ---------------------------------------------------------------- 重置時的 CS
def f_reset():
    f = Fig("f-reset", 300, "CS 暫存器分成看得到的選擇子 f000 和 CPU 內部的段基底 ffff0000。重置時取指令用段基底加 EIP，"
            "得到 0xFFFFFFF0，是 4 GB 的最頂端，主機板把 BIOS ROM 對應在那裡；同一份 ROM 也出現在 1 MB 之內的 0xF0000 到 0xFFFFF。"
            "用 real mode 的公式 f000 乘 16 加 fff0 算出來的是 0xFFFF0，是 1 MB 內那份副本的同一個位置")
    f.text(20, 30, "重置瞬間的 CS 與 EIP（info registers 讀到的值）", "s-head")
    # CS register
    f.text(20, 70, "CS")
    f.labeled(60, 48, 120, 40, "f000", "選擇子（看得到）", role="cpu", title_cls="s-key")
    f.labeled(186, 48, 150, 40, "ffff0000", "段基底（CPU 內部）", role="cpu", title_cls="s-key")
    f.labeled(342, 48, 110, 40, "0000ffff", "上限", role="cpu", title_cls="s-mono")
    f.text(20, 130, "EIP")
    f.labeled(60, 108, 120, 40, "0000fff0", "指令指標", role="cpu", title_cls="s-key")
    # sums
    f.line(261, 88, 261, 176)
    f.line(120, 148, 230, 176)
    f.labeled(130, 178, 260, 40, "ffff0000 + fff0 = 0xFFFFFFF0", "重置後第一次取指令", role="cpu", title_cls="s-key")
    f.text(20, 252, "real mode 的公式：", "s-sm")
    f.text(130, 252, "f000 × 16 + fff0 = 0x000FFFF0", "s-mono")
    f.text(20, 272, "第一個跨段 jmp 之後，段基底才變回「選擇子 × 16」，CPU 回到 1 MB 內的那份 ROM。", "s-sm")
    # address column
    ax, aw = 560, 200
    f.text(ax, 30, "實體位址空間（不照比例）", "s-head")
    f.labeled(ax, 44, aw, 50, "BIOS ROM（最頂端的 64 KB）", "0xFFFF0000–0xFFFFFFFF", role="bios")
    f.text(ax + aw + 8, 86, "← 0xFFFFFFF0", "s-mono")
    f.box(ax, 100, aw, 60, dashed=True, faint=True)
    f.ctext(ax + aw / 2, 134, "…（約 4 GB 的空間）", "s-sm")
    f.labeled(ax, 166, aw, 50, "BIOS ROM（1 MB 內的副本）", "0xF0000–0xFFFFF", role="bios")
    f.text(ax + aw + 8, 208, "← 0xFFFF0", "s-mono")
    f.box(ax, 222, aw, 44, dashed=True, faint=True)
    f.ctext(ax + aw / 2, 249, "0x00000–0xEFFFF", "s-mono")
    f.line(390, 198, ax - 6, 86)
    return figure(f, "CS 有一半看不到：重置時段基底是 <code>ffff0000</code>，所以第一條指令在 4 GB 頂端，不是 real mode 公式算出的 0xFFFF0。兩個位址放的是同一份 BIOS ROM。")


# ---------------------------------------------------------------- 交棒時 BIOS 保證什麼
def f_handoff():
    f = Fig("f-handoff", 300, "BIOS 跳進 bootloader 時保證的：512 bytes 在 0x7C00 到 0x7DFF、最後兩 byte 是 55 AA、DL 是開機磁碟編號、"
            "CPU 在 real mode 從實體位址 0x7C00 執行，但 CS:IP 可能是 0000:7C00 也可能是 07C0:0000，兩者都算出 0x07C00。"
            "不保證的：DS、ES、SS、SP，boot.S 一進來就自己設")
    f.text(20, 28, "BIOS 保證", "s-head")
    f.labeled(20, 40, 410, 44, "0x7C00–0x7DFF 是第一個磁區的 512 bytes", "monitor 讀 0x7DFE：0x55 0xaa", role="bios",
              href="#sig")
    f.labeled(20, 92, 410, 44, "DL = 開機磁碟的編號", "Step 1 用不到，Step 2 讀磁碟時要用", role="bios")
    f.text(20, 162, "CS:IP 指到實體位址 0x7C00，但寫法有兩種：", "s-lbl")
    f.labeled(20, 174, 200, 44, "0000:7C00", "0x0000 × 16 + 0x7C00", role="cpu", title_cls="s-key")
    f.labeled(230, 174, 200, 44, "07C0:0000", "0x07C0 × 16 + 0x0000", role="cpu", title_cls="s-key")
    f.line(120, 218, 210, 246)
    f.line(330, 218, 240, 246)
    f.labeled(130, 248, 190, 34, "= 0x07C00", role="cpu", title_cls="s-key")
    f.text(330, 270, "boot.S 只用相對跳躍，", "s-sm")
    f.text(330, 286, "兩種都能跑", "s-sm")
    # 不保證
    f.text(480, 28, "不保證（BIOS 留下什麼都有可能）", "s-head")
    for i, (r, use) in enumerate([("DS", "lodsb 讀字串用 DS:SI"), ("ES", "字串指令的另一個段"),
                                  ("SS", "堆疊的段"), ("SP", "堆疊頂端")]):
        y = 40 + i * 52
        f.labeled(480, y, 70, 44, r, role="cpu", title_cls="s-key")
        f.box(556, y, 90, 44, dashed=True, faint=True)
        f.ctext(601, y + 27, "？", "s-lbl")
        f.text(654, y + 20, use, "s-sm")
        f.text(654, y + 37, "→ boot.S 設成 " + ("0x7C00" if r == "SP" else "0"), "s-sm")
    f.text(480, 268, "所以 boot.S 開頭固定是：cli、DS = ES = SS = 0、", "s-sm")
    f.text(480, 286, "SP = 0x7C00、sti（下面 boot.S 的第一段）", "s-sm")
    return figure(f, "交棒時能相信的只有左邊三件事。右邊四個暫存器是什麼值都有可能，bootloader 要自己設；CS 雖然不確定，但只用相對跳躍就不必管它。")


# ---------------------------------------------------------------- 1 MB 之內的地圖
REGIONS = [  # (起, 止, 名稱, 說明, 角色, 高度)
    ("0x00000", "0x003FF", "中斷向量表（IVT）", "256 個 × 4 bytes", "cpu", 34),
    ("0x00400", "0x004FF", "BIOS 資料區（BDA）", "0x413 = 0x027F：639 KB 可用", "bios", 34),
    ("0x00500", "0x07BFF", "可用", "堆疊：SP = 0x7C00，push 往低位址（圖上往上）", None, 70),
    ("0x07C00", "0x07DFF", "開機磁區 512 bytes", "boot.bin 被載到這裡", "asm", 34),
    ("0x07E00", "0x9FBFF", "可用", "Step 2 把 Stage 2 讀到 0x7E00", None, 54),
    ("0x9FC00", "0x9FFFF", "延伸 BIOS 資料區（EBDA）", "0x40E = 0x9FC0", "bios", 30),
    ("0xA0000", "0xBFFFF", "VGA 顯示記憶體", "文字模式在 0xB8000（Step 3 起直接寫）", "dev", 34),
    ("0xC0000", "0xEFFFF", "擴充 ROM 與保留區", "顯示卡的 BIOS 在 0xC0000", "bios", 30),
    ("0xF0000", "0xFFFFF", "BIOS ROM", "重置後執行的 0xFFFF0 在這裡", "bios", 30),
]


def f_memmap():
    f = Fig("f-memmap", 450, "real mode 看得到的前 1 MB，由低往高：0 起是中斷向量表，0x400 起是 BIOS 資料區，0x500 到 0x7BFF 可用，"
            "堆疊從 0x7C00 往下長；0x7C00 到 0x7DFF 是我們的開機磁區；0x7E00 起可用，Step 2 把 Stage 2 放在這裡；"
            "0x9FC00 起是延伸 BIOS 資料區；0xA0000 起是 VGA 記憶體；0xC0000 起是擴充 ROM；0xF0000 起是 BIOS ROM")
    f.text(20, 24, "DS = ES = SS = 0 之後，偏移就等於實體位址。前 1 MB 的樣子（高度不照比例）：", "s-head")
    y = 40
    tops = {}
    for start, end, name, note, role, h in REGIONS:
        f.text(150, y + h / 2 + 4, start, "s-mono", anchor="end")
        f.box(160, y, 300, h, role=role, rx=3, dashed=role is None, faint=role is None)
        f.ctext(310, y + h / 2 + 4.5, name, "s-lbl" if role else "s-sm")
        f.text(476, y + h / 2 + 4, note, "s-sm")
        tops[start] = (y, h)
        y += h + 4
    f.text(150, y + 10, "0xFFFFF", "s-mono", anchor="end")
    # stack arrow inside the free area below 0x7C00
    sy, sh = tops["0x00500"]
    f.line(420, sy + sh - 4, 420, sy + 14)
    f.text(410, sy + sh - 8, "SP", "s-key", anchor="end")
    return figure(f, "bootloader 夾在 BIOS 的資料中間：下面是中斷向量表與 BIOS 資料區，上面一路可用到 0x9FC00。兩個數字是 QEMU monitor 從 BIOS 資料區讀出來的（@@S:why@@ 的實跑）。")


# ---------------------------------------------------------------- 印字迴圈
STR = ["H", "e", "l", "l", "o", ",", "20", "O", "S", "!", "0d", "0a", "00"]


def f_print():
    f = Fig("f-print", 330, "左邊是 print_loop 的流程：lodsb 從 DS:SI 讀一個 byte 到 AL、SI 加一；AL 是 0 就跳到 halt；"
            "否則 AH 設 0x0E、BX 設 7，int 0x10 讓 BIOS 印出 AL，再跳回 lodsb。右邊是 0x7C22 起的 13 個 bytes，"
            "SI 從 0x7C22 一格一格往右，第 13 次讀到 00 時結束")
    f.text(20, 24, "print_loop（boot.S 第 80–92 行）", "s-head")
    f.labeled(20, 36, 250, 40, "lodsb", "AL = [DS:SI]，SI 加 1", role="asm", title_cls="s-key")
    f.line(145, 76, 145, 94)
    f.labeled(20, 96, 250, 40, "testb %al, %al；jz halt", "AL 是 0 嗎？", role="asm", title_cls="s-key")
    f.line(145, 136, 145, 154)
    f.labeled(20, 156, 250, 40, "AH = 0x0E，BX = 0x0007", "teletype、第 0 頁、白字黑底", role="asm", title_cls="s-key")
    f.line(145, 196, 145, 214)
    f.labeled(20, 216, 250, 40, "int $0x10", "BIOS 印出 AL、游標往後", role="bios", title_cls="s-key")
    f.path("M20,236 H4 V56 H18")
    f.raw('<text class="s-sm" x="15" y="160" transform="rotate(-90 15 160)" text-anchor="middle">jmp</text>')
    f.path("M270,116 H300 V286 H272")
    f.text(306, 205, "是 0", "s-sm")
    f.labeled(20, 270, 250, 34, "halt：cli；hlt", role="asm", title_cls="s-key")
    # bytes
    bx, by, bw = 360, 70, 40
    f.text(bx, 40, "DS:SI 走過的 13 個 bytes（0x7C22 起）", "s-head")
    for i, c in enumerate(STR):
        hex_ = len(c) == 2
        f.box(bx + i * bw, by, bw - 3, 30, role="asm", rx=3)
        f.ctext(bx + i * bw + (bw - 3) / 2, by + 20, c, "s-mono" if hex_ else "s-key")
    f.text(bx, by - 8, "0x7C22", "s-mono")
    f.text(bx + 12 * bw + bw - 3, by - 8, "0x7C2E", "s-mono", anchor="end")
    # SI arrows
    for i, lab in [(0, "第 1 次：SI = 0x7C22，AL = 'H'"), (9, "第 10 次：AL = '!'"), (12, "第 13 次：AL = 0 → halt")]:
        x = bx + i * bw + (bw - 3) / 2
        yy = by + 50 + (0 if i == 0 else 34 if i == 9 else 68)
        f.line(x, yy - 6, x, by + 34)
        f.text(min(x - 4, 900 - 10), yy + 8, lab, "s-sm", anchor="start" if i == 0 else "end")
    f.text(bx, 272, "前 12 個 byte 各走一圈（印一個字），", "s-sm")
    f.text(bx, 290, "第 13 個 byte 是 .asciz 補的 0，迴圈在這裡結束。", "s-sm")
    return figure(f, "迴圈的結束條件藏在資料裡：<code>.asciz</code> 在字串後面補一個 0，<code>lodsb</code> 讀到它，<code>jz</code> 就跳去停機。")


# ---------------------------------------------------------------- BIOS 的開機順序
def f_bootorder():
    f = Fig("f-bootorder", 300, "SeaBIOS 先讀硬碟的第一個磁區，檢查最後兩 byte 是不是 55 AA：是就把磁碟編號放進 DL、跳到 0x7C00；"
            "簽名改成 00 00 時印出 not a bootable disk，接著依序試軟碟、光碟都讀不到，最後交給網卡的 iPXE 網路開機")
    f.text(20, 24, "SeaBIOS 的開機順序（簽名改成 00 00 時實跑的輸出）", "s-head")
    f.labeled(20, 40, 200, 46, "硬碟", "讀第一個磁區到 0x7C00", role="dev")
    f.line(120, 86, 120, 112)
    f.labeled(20, 114, 200, 46, "最後兩 byte 是 55 AA？", "只看這 2 bytes，不看內容", role="bios")
    f.line(220, 137, 300, 137)
    f.text(260, 130, "是", "s-sm", anchor="middle")
    f.labeled(302, 114, 230, 46, "DL = 磁碟編號，跳到 0x7C00", "我們的第一條指令 cli", role="asm")
    f.line(120, 160, 120, 196)
    f.text(130, 184, "不是：Boot failed: not a bootable disk", "s-sm")
    msgs = [("軟碟", "could not read the boot disk", "dev"), ("光碟", "Could not read from CDROM", "dev"),
            ("ROM：iPXE", "網路開機，找 DHCP 伺服器…", "bios")]
    x = 20
    for i, (t, m, r) in enumerate(msgs):
        f.labeled(x, 198, 200, 46, t, "沒插" if i < 2 else "網卡上的韌體", role=r)
        f.text(x + 100, 266, m, "s-sm", anchor="middle")
        if i < 2:
            f.line(x + 200, 221, x + 258, 221)
            f.text(x + 229, 214, "失敗", "s-sm", anchor="middle")
        x += 260
    f.text(20, 292, "簽名不對時，我們的程式一個 byte 都沒執行。", "s-sm")
    return figure(f, "簽名不對，BIOS 連看都不看程式碼就換下一個裝置。每一格下面是那次實跑真正印出的訊息。")


# ---------------------------------------------------------------- .fill 的算術
def f_fill():
    f = Fig("f-fill", 220, "上：正常的 boot.S，程式碼與字串 47 bytes，.fill 補 463 個 0，簽名在第 510 byte，共 512。"
            "下：在字串前塞 500 個 nop，內容變成 547 bytes，.fill 要補的數量變成負 37，GAS 只警告並略過，簽名接在 547 之後，"
            "產物 549 bytes，Makefile 的大小檢查讓建置失敗")
    scale = 1.4
    def bar(y, parts, total_lbl):
        x = 20
        for w, lab, role, dashed in parts:
            ww = w * scale
            f.box(x, y, ww, 34, role=role, rx=2, dashed=dashed, faint=dashed)
            if ww > 60:
                f.ctext(x + ww / 2, y + 22, lab, "s-sm")
            x += ww
        f.text(x + 8, y + 22, total_lbl, "s-lbl")
        return x
    f.text(20, 24, "正常：.fill 510 - (. - _start) = 510 - 47 = 463", "s-head")
    bar(34, [(47, "47", "asm", False), (463, ".fill 補的 0：463", None, False), (8, "", "bios", False)], "512 ✓")
    f.text(20 + 518 * scale - 16, 82, "55 AA 在 510", "s-sm", anchor="end")
    f.text(20, 122, "太長：.fill 510 - 547 = -37 → GAS 只警告，略過", "s-head")
    end = bar(132, [(47, "47", "asm", False), (500, "500 個 nop（0x90）", "asm", False), (8, "", "bios", False)],
              "549 ✗")
    f.text(end - 4, 180, "55 AA 落在 547", "s-sm", anchor="end")
    f.text(20, 206, "擋下來的不是組譯器，是 Makefile：「ERROR: boot.bin is 549 bytes, expected 512」。（簽名寬度放大畫）", "s-sm")
    return figure(f, "<code>.fill</code> 的數量是算出來的：內容超過 510 bytes 時它變成負數，GAS 略過它、簽名就不在第 510 byte。")


# ---------------------------------------------------------------- 連結位址
def f_reloc():
    f = Fig("f-reloc", 330, "組譯器只知道 msg 在 .text 開頭往後 0x22。boot.ld 說 .text 從 0x7C00 開始時，linker 把 movw $msg, %si "
            "填成 be 22 7c，lodsb 從 0x7C22 讀到 H。改成從 0 開始時填成 be 22 00，程式照樣在 0x7C00 執行，"
            "但 lodsb 從 0x0022 讀：那裡是中斷向量表第 8 格，0x20 起的 bytes 是 a5 fe 00 f0，0x22 是 00，迴圈立刻結束")
    f.text(20, 24, "msg 的位址是 linker 填的", "s-head")
    f.labeled(20, 40, 230, 50, "boot.o（組譯器）", "msg = .text 開頭 + 0x22", role="host")
    f.labeled(330, 40, 250, 50, "boot.ld：. = 0x7C00;", "linker 填進 0x7C00 + 0x22", role="host")
    f.labeled(330, 190, 250, 50, "改成 . = 0x0000;", "linker 填進 0x0000 + 0x22", role="host", dashed=True)
    f.line(250, 65, 328, 65)
    f.path("M135,90 V215 H328")
    f.labeled(640, 40, 240, 50, "be 22 7c", "movw $0x7C22, %si", role="asm", title_cls="s-key")
    f.labeled(640, 190, 240, 50, "be 22 00", "movw $0x0022, %si", role="asm", title_cls="s-key")
    f.line(580, 65, 638, 65)
    f.line(580, 215, 638, 215)
    # results
    f.text(640, 116, "lodsb 讀 0x7C22 → 'H'", "s-sm")
    f.text(640, 134, "→ 印出 Hello, OS!", "s-sm")
    f.text(20, 282, "0x20 起的 8 bytes（monitor 的 xp）：中斷向量表第 8 格（計時器）＝ 偏移 fea5、段 f000", "s-sm")
    xs = 20
    for i, b in enumerate(["a5", "fe", "00", "f0", "87", "e9", "00", "f0"]):
        hl = i == 2
        f.box(xs + i * 46, 292, 42, 28, role="cpu" if hl else None, rx=3, dashed=not hl, faint=not hl)
        f.ctext(xs + i * 46 + 21, 311, b, "s-key" if hl else "s-mono")
    f.text(xs + 8 * 46 + 8, 311, "← 0x22 是 00：lodsb 讀到 0，jz halt，什麼都沒印", "s-sm")
    f.text(640, 266, "lodsb 讀 0x0022 ↓", "s-sm")
    return figure(f, "程式在記憶體裡的位置和 linker 以為的位置不一致時，壞掉的只有寫死的絕對位址。相對跳躍照常，所以症狀是「沒印」，不是當機。")


# ---------------------------------------------------------------- 建置流程
def f_pipeline():
    f = Fig("f-pipeline", 230, "boot.S 經過 as --32 變成 1064 bytes 的 boot.o，ld -m elf_i386 照 boot.ld 連結成 3948 bytes 的 boot.elf，"
            "objcopy -O binary 只留 512 bytes 的機器碼 boot.bin，Makefile 最後檢查大小剛好是 512")
    items = [("boot.S", "原始碼", "asm"), ("boot.o", "1064 bytes，ELF", "host"), ("boot.elf", "3948 bytes，ELF", "host"),
             ("boot.bin", "512 bytes，機器碼", "asm")]
    tools = [["as --32"], ["ld -m elf_i386", "-T boot/boot.ld"], ["objcopy", "-O binary"]]
    x, bw, gap = 20, 130, 113
    for i, (t, s, r) in enumerate(items):
        f.labeled(x, 60, bw, 50, t, s, role=r, title_cls="s-key")
        if i < 3:
            f.line(x + bw + 2, 85, x + bw + gap - 2, 85)
            n = len(tools[i])
            for j, part in enumerate(tools[i]):
                f.ctext(x + bw + gap / 2, 78 - 14 * (n - 1) + 14 * j - 2, part, "s-mono")
        x += bw + gap
    f.text(20, 30, "make 的三個步驟（Makefile 第 44–58 行）", "s-head")
    f.line(814, 110, 814, 148)
    f.labeled(680, 150, 200, 46, "大小剛好 512？", "不是就 ERROR，make 失敗", role="host")
    f.text(20, 150, "boot.o、boot.elf 比 512 大：多出來的是 ELF 檔頭、section 表、符號表。", "s-sm")
    f.text(20, 170, "BIOS 只認機器碼本身，所以最後要 objcopy -O binary。", "s-sm")
    f.text(20, 190, "Step 1 用系統的 as、ld（加 --32、-m elf_i386），還不是 Step 0 的 i686-elf-*。", "s-sm")
    return figure(f, "三個工具各做一件事：組譯、照 linker script 擺位址、剝掉 ELF 只留機器碼。最後那個大小檢查是 @@S:sig@@ 裡唯一擋得住錯誤的人。")


FIGS = {"f-serial": f_serial, "f-reset": f_reset, "f-handoff": f_handoff, "f-memmap": f_memmap,
        "f-print": f_print, "f-bootorder": f_bootorder, "f-fill": f_fill, "f-reloc": f_reloc,
        "f-pipeline": f_pipeline}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
