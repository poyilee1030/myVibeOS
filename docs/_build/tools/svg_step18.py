#!/usr/bin/env python3
"""寫作用：產生 Step 18 章裡的機制圖，寫進 docs/_build/src/step18.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step18.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step18.py f-cr0      # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step18.body.html"


# ---------------------------------------------------------------- CR0 的三個位元
def f_cr0():
    f = Fig("f-cr0", 250, "CR0 暫存器的 32 個位元裡，這本書用到三個：bit 0 PE（Step 3 切進 protected mode）、"
            "bit 16 WP（這一章：ring 0 也遵守唯讀）、bit 31 PG（Step 10 開分頁）。其餘位元維持 BIOS 與 CPU 的預設")
    f.text(20, 26, "CR0（32 bits，高位在左）", "s-head")
    x0, w = 20, 860 / 32
    marks = {31: ("PG", "bios"), 16: ("WP", "dev"), 0: ("PE", "c")}
    for i in range(32):
        bit = 31 - i
        x = x0 + i * w
        role = marks[bit][1] if bit in marks else None
        f.box(x, 40, w - 2, 34, role=role, rx=2, faint=role is None)
        if bit in marks:
            f.ctext(x + (w - 2) / 2, 62, marks[bit][0], "s-mono")
        if bit in (31, 16, 0) or bit % 8 == 0:
            f.ctext(x + (w - 2) / 2, 92, str(bit), "s-mono")
    notes = [(31, "PG：開分頁（Step 10）", "0x80000000"), (16, "WP：ring 0 也遵守唯讀（這一章）", "0x00010000"),
             (0, "PE：protected mode（Step 3）", "0x00000001")]
    for k, (bit, t, mask) in enumerate(notes):
        cx = x0 + (31 - bit) * w + (w - 2) / 2
        y = 130 + k * 34
        f.path(f"M{cx:g},100 L{cx:g},{y - 4:g}", arrow=False, dashed=True)
        tx = cx + 10 if bit != 0 else cx - 10
        anchor = None if bit != 0 else "end"
        f.text(tx, y, f"{t}　{mask}", "s-sm", anchor=anchor)
    f.text(20, 236, "WP 是 Write Protect：0 的時候，R/W 位元只管 ring 3；1 的時候 ring 0 寫唯讀的頁也 #PF。", "s-sm")
    return figure(f, "開分頁要設 PG，讓 kernel 也遵守唯讀要另外設 WP。兩個是獨立的位元：Step 10 只設了前者。")


# ---------------------------------------------------------------- 誰寫、寫什麼頁、結果
def f_wp():
    f = Fig("f-wp", 270, "寫入一頁的結果取決於三件事：誰在寫（ring 3 或 ring 0）、PTE 的 R/W 位元、CR0.WP。"
            "ring 3 寫可寫的頁成功、寫唯讀的頁 #PF，和 WP 無關；ring 0 寫可寫的頁成功；"
            "ring 0 寫唯讀的頁，WP = 0 時默默寫進去，WP = 1 時 #PF")
    cols = [("", 140), ("R/W = 1（可寫）", 230), ("R/W = 0，WP = 0", 240), ("R/W = 0，WP = 1", 240)]
    x = 20
    xs = []
    for t, w in cols:
        xs.append((x, w))
        if t:
            f.labeled(x, 30, w - 8, 36, t, role="asm", title_cls="s-sm")
        x += w
    rows = [("ring 3 寫", [("成功", "c"), ("#PF（使用者的錯）", "bios"), ("#PF（使用者的錯）", "bios")]),
            ("ring 0 寫", [("成功", "c"), ("默默寫進去", "dev"), ("#PF（kernel 的錯）", "bios")])]
    for r, (who, cells) in enumerate(rows):
        y = 80 + r * 60
        f.labeled(xs[0][0], y, xs[0][1] - 8, 48, who, role="cpu")
        for c, (t, role) in enumerate(cells):
            cx, cw = xs[c + 1]
            f.labeled(cx, y, cw - 8, 48, t, role=role, title_cls="s-sm")
    f.text(20, 230, "Step 10 到 17 一直在右下角左邊那一格：kernel 寫 ELF 的 text 頁沒出事，是因為 WP 沒開，不是因為那一頁可寫。", "s-sm")
    f.text(20, 254, "開了 WP，kernel 的錯在 CPU 這一層就現形，而不是默默改掉使用者不該被改的頁。", "s-sm")
    return figure(f, "唯一受 WP 影響的是右下角兩格：kernel 寫唯讀的頁。這一章把它從「默默寫進去」換成「#PF」。")


# ---------------------------------------------------------------- loader 的三個時刻
def f_loader():
    f = Fig("f-loader", 330, "ELF loader 處理 text 頁的三個時刻：第一趟用目前的位址空間映射成 P U W（可寫）；"
            "第二趟切到新行程的 CR3，清 0、用 fat_read 把 text 讀進去；讀完把 text 頁的 W 拿掉、invlpg，"
            "之後 ring 0 和 ring 3 都只能讀它。data 頁與堆疊頁一路都是 P U W")
    f.text(20, 26, "0x40000000（text 頁）的 PTE 低 3 位", "s-head")
    steps = [("① 第一趟：配頁、映射", "P U W", "目前的 CR3，不寫使用者的頁", "dev"),
             ("② 第二趟：清 0、讀進來", "P U W", "CR3 = 新行程的，關中斷", "dev"),
             ("③ 讀完：拿掉 W", "P U –", "pd_map 改 PTE、invlpg", "c")]
    for i, (t, bits, sub, role) in enumerate(steps):
        x = 20 + i * 290
        f.labeled(x, 40, 270, 40, t, role="asm", title_cls="s-sm")
        f.labeled(x, 92, 270, 52, bits, sub=sub, role=role, title_cls="s-key")
        if i:
            f.line(x - 16, 118, x - 4, 118)
    f.text(20, 180, "0x40001000（data 頁）、0x403FF000（堆疊頁）：一路都是 P U W，③ 不動它們。", "s-sm")
    f.text(20, 210, "為什麼不在 ① 就映射成 P U –（Step 17 的做法）？", "s-lbl")
    f.text(20, 236, "WP 開著的話，② 的第一個寫入（把頁清 0）就在 kernel 裡 #PF：loader 自己被自己的權限擋下。", "s-sm")
    f.text(20, 260, "為什麼 ③ 要 invlpg？② 寫入時 CPU 把「可寫」的翻譯放進 TLB；不清掉的話，", "s-sm")
    f.text(20, 284, "改了 PTE 之後 CPU 仍可能照 TLB 裡的舊翻譯讓寫入通過，直到 TLB 被換掉為止。", "s-sm")
    f.text(20, 314, "③ 之後 CR3 換回 kernel 的，整個 TLB 也會清掉；invlpg 是不依賴這件事的寫法。", "s-sm")
    return figure(f, "權限分兩段給：寫進去的時候可寫，交給使用者之前才收回。這是 kernel 開了 WP 之後裝東西進唯讀頁的標準做法。")


# ---------------------------------------------------------------- 兩段共用一頁
def f_share():
    f = Fig("f-share", 250, "如果 text 段與 data 段落在同一頁（例如 text 到 0x40000F00、data 從 0x40000F00 起），"
            "那一頁被可寫的 data 段蓋到，page_writable 回 1，③ 不拿掉它的 W；只有完全沒被可寫段蓋到的頁才改成唯讀。"
            "elf.ld 把 data 對齊到下一頁，正是為了不讓兩段共用一頁")
    f.text(20, 26, "假想的 ELF：text 和 data 擠在同一頁", "s-head")
    f.box(20, 40, 860, 56, role=None, rx=4, faint=True)
    f.labeled(24, 44, 560, 48, "text 段（r-x）", role="c", title_cls="s-sm")
    f.labeled(588, 44, 288, 48, "data 段（rw-）", role="dev", title_cls="s-sm")
    f.text(20, 114, "0x40000000", "s-mono")
    f.text(588, 114, "0x40000F00", "s-mono")
    f.text(800, 114, "0x40001000", "s-mono")
    f.text(20, 150, "page_writable(ph, n, 0x40000000)：有一個 PF_W 的段和 [0x40000000, 0x40001000) 重疊 → 1 → 這一頁留著 W。", "s-sm")
    f.text(20, 176, "代價：text 那部分也可寫了，使用者程式可以改自己的程式碼。不留的話，data 寫不進去，程式一跑就 #PF。", "s-sm")
    f.text(20, 210, "user/elf.ld 的 . = ALIGN(0x1000) 讓 data 從下一頁開始：兩段不共用任何一頁，各自的權限才分得開。", "s-sm")
    f.text(20, 234, "Linux 的做法一樣：段的權限以頁為單位，連結器把不同權限的段放進不同的頁。", "s-sm")
    return figure(f, "權限的單位是頁，不是段。兩段共用一頁時只能取比較寬的那一個。")


# ---------------------------------------------------------------- 兩層防線
def f_layers():
    f = Fig("f-layers", 330, "kernel 往使用者記憶體寫的兩層防線：第一層是軟體，copy_to_user 先用 user_range_ok 查每一頁的 P、U、W，"
            "不合格就回 -EFAULT，system call 正常返回；第二層是硬體，CR0.WP 打開時，kernel 若繞過第一層直接寫唯讀的頁，"
            "CPU 在 ring 0 觸發 #PF，kernel 停機。實驗把第一層的 W 檢查拿掉，就是走到第二層")
    f.labeled(20, 40, 210, 52, "sys_xxx(regs)", sub="要寫回使用者的指標", role="asm")
    f.labeled(280, 40, 260, 52, "copy_to_user(udst, src, len)", sub="第一層：user_range_ok(…, write = 1)", role="c")
    f.labeled(600, 40, 280, 52, "回 -EFAULT", sub="一個 byte 都沒寫；system call 照常返回", role="c")
    f.line(234, 66, 276, 66)
    f.line(544, 66, 596, 66)
    f.text(560, 34, "不合格", "s-sm")
    f.labeled(280, 150, 260, 52, "逐 byte 寫進使用者的頁", sub="檢查通過才走到這裡", role="dev")
    f.line(410, 96, 410, 146)
    f.text(420, 128, "合格", "s-sm")
    f.labeled(600, 150, 280, 52, "CPU：CR0.WP = 1、PTE 的 R/W = 0", sub="第二層：#PF（protection, write, kernel）", role="bios")
    f.line(544, 176, 596, 176, dashed=True)
    f.text(548, 222, "只有第一層漏了（bug）才會走到這裡", "s-sm")
    f.labeled(600, 240, 280, 44, "kernel 停機（ring 0 的 #PF 沒人修）", role="bios", title_cls="s-sm")
    f.line(740, 206, 740, 236)
    f.text(20, 250, "第一層把使用者的錯變成一個錯誤碼；", "s-sm")
    f.text(20, 274, "第二層把 kernel 的錯變成一次當機，", "s-sm")
    f.text(20, 298, "而不是一個默默被改掉的唯讀頁。", "s-sm")
    return figure(f, "copy_to_user 擋使用者，CR0.WP 擋 kernel 自己。少了第一層，使用者能讓 kernel 停機；少了第二層，kernel 的 bug 不會被發現。")


# ---------------------------------------------------------------- 讀與寫要哪些位元
def f_bits():
    f = Fig("f-bits", 280, "PDE 與 PTE 的低 3 位是 P（bit 0）、R/W（bit 1）、U/S（bit 2）。user_range_ok 用一個遮罩 need 檢查："
            "讀的時候 need = P | U = 0x5，寫的時候 need = P | W | U = 0x7。PDE 與 PTE 都要包含 need 的每一位，"
            "和 CPU 自己檢查 ring 3 存取時的規則一樣")
    f.text(20, 26, "PDE / PTE 的低 3 位", "s-head")
    for i, (name, bit, role) in enumerate((("U/S", 2, "dev"), ("R/W", 1, "bios"), ("P", 0, "c"))):
        x = 20 + i * 90
        f.labeled(x, 40, 82, 44, name, sub=f"bit {bit}", role=role, title_cls="s-key")
    rows = [("copy_from_user（讀）", "need = P | U", "0x5", "唯讀與可寫的使用者頁都行"),
            ("copy_to_user（寫）", "need = P | W | U", "0x7", "只有可寫的使用者頁")]
    for r, (who, need, v, ok) in enumerate(rows):
        y = 104 + r * 56
        f.labeled(20, y, 250, 44, who, role="asm", title_cls="s-sm")
        f.labeled(290, y, 220, 44, need, sub=v, role="c", title_cls="s-mono")
        f.labeled(530, y, 350, 44, ok, role=None, title_cls="s-sm")
    f.text(20, 244, "兩層都要查：Step 10 起 PDE 一律開 W、Step 14 起使用者區的 PDE 開 U，所以實際上擋下來的都是 PTE；", "s-sm")
    f.text(20, 268, "但 CPU 是兩層取比較嚴的那一層，軟體的檢查照抄同一條規則，以後 PDE 收緊了也不會漏。", "s-sm")
    return figure(f, "Step 15 的 user_range_ok 只查 P 和 U，夠讀不夠寫。這一章加一個參數，寫的時候多查 R/W。")


# ---------------------------------------------------------------- 開機測試的四個位址
def f_range():
    f = Fig("f-range", 346, "開機測試的位址空間：0x00100000 是 kernel 的頁（沒有 U）、0x40000000 唯讀、0x40001000 可寫、"
            "0x40002000 沒有映射。四個呼叫：copy_to_user 寫 0x40000000 被擋（-14）；寫 0x40001000 成功（0）；"
            "從 0x40001FFE 寫 4 bytes，前兩個在可寫頁、後兩個跑進沒映射的頁，整段被擋（-14），一個 byte 都沒寫；"
            "copy_from_user 讀 0x00100000 被擋（-14）")
    f.text(20, 26, "測試的位址空間（uaccess_selftest 建的那一份）", "s-head")
    cols = [("0x00100000", "kernel 的頁", "P – W", "asm"), ("0x40000000", "唯讀", "P U –", "c"),
            ("0x40001000", "可寫", "P U W", "dev"), ("0x40002000", "沒有映射", "", None)]
    x0, cw = 300, 146
    for i, (a, t, bits, role) in enumerate(cols):
        x = x0 + i * cw
        f.labeled(x, 40, cw - 8, 46, t, sub=bits or None, role=role, title_cls="s-sm", faint=role is None,
                  dashed=role is None)
        f.text(x, 102, a, "s-mono")
    rows = [("copy_to_user(0x40000000, 4)", "-14：唯讀頁", 1, 0.0, 0.12, "bios"),
            ("copy_to_user(0x40001000, 4)", "0：成功", 2, 0.0, 0.12, "c"),
            ("copy_to_user(0x40001FFE, 4)", "-14：後半跑進沒映射的頁", 2, 0.88, 1.12, "bios"),
            ("copy_from_user(0x00100000, 4)", "-14：沒有 U", 0, 0.0, 0.12, "bios")]
    for r, (call, res, col, a, b, role) in enumerate(rows):
        y = 124 + r * 46
        f.text(20, y + 14, call, "s-mono")
        f.text(20, y + 32, res, "s-sm")
        for i in range(4):
            f.box(x0 + i * cw, y + 4, cw - 8, 30, rx=3, faint=True)
        bx = x0 + col * cw + a * (cw - 8)
        f.box(bx, y + 9, (b - a) * (cw - 8), 20, role=role, rx=3)
    f.text(20, 332, "第三個呼叫有一半是合法的：檢查以「整段」為單位，任何一頁不合格就整段不做，不留半套資料。", "s-sm")
    return figure(f, "copy 系列函式的檢查單位是整段範圍：每一頁都合格才開始複製。")


# ---------------------------------------------------------------- sys_write 分段抄
def f_chunk():
    f = Fig("f-chunk", 312, "sys_write(fd, buf, 300)：每次用 copy_from_user 抄 128 bytes 進 kernel 堆疊上的 chunk，再印到螢幕；"
            "三次分別是 128、128、44 bytes。如果第三段跑進沒映射的頁，copy_from_user 回 -EFAULT，"
            "sys_write 回傳已經印出去的 256；第一段就失敗才回 -14")
    f.text(20, 26, "使用者的 buf（300 bytes）", "s-head")
    segs = [(128, "第 1 段 128"), (128, "第 2 段 128"), (44, "44")]
    x = 20
    scale = 2.2
    mids = []
    for n, t in segs:
        w = n * scale
        f.labeled(x, 40, w - 4, 40, t, role="dev", title_cls="s-sm")
        mids.append(x + (w - 4) / 2)
        x += w
    f.labeled(20, 150, 290, 52, "char chunk[128]", sub="kernel 堆疊上", role="c")
    f.labeled(400, 150, 200, 52, "vga_putchar × n", sub="螢幕與 COM1", role="asm")
    for m in mids:
        f.line(m, 84, 165, 146)
    f.line(314, 176, 396, 176)
    f.text(696, 56, "每一段先 copy_from_user", "s-sm")
    f.text(696, 78, "（檢查 → 複製），再印", "s-sm")
    f.text(20, 238, "中途失敗：回傳已經印出去的 bytes 數（256），和 Linux 一樣；一個都沒印才回 -14。", "s-sm")
    f.text(20, 262, "每一段另外在頁的邊界截斷（圖裡的 buf 沒有跨頁）：抄不到的那一段一定從壞的那一頁開始。", "s-sm")
    f.text(20, 286, "hello 的兩個壞指標都在第一段就失敗，所以照舊印 -14。", "s-sm")
    return figure(f, "kernel 不在使用者的記憶體上做事：先抄進自己的緩衝區，再從那裡印。")


# ---------------------------------------------------------------- 測試怎麼接住 kernel 的 #PF
def f_probe():
    f = Fig("f-probe", 340, "uaccess_selftest 讓 kernel 直接寫唯讀頁：CPU 觸發 #PF（error code 3），isr_handler 查到 14 號的 handler"
            "是測試暫時換上的 wp_probe；wp_probe 檢查是 kernel、而且是 0x40000000，記下 error code，用 pd_map 把那一頁改成可寫，"
            "回 1；isr_handler 直接返回，iret 回到那條寫入重新執行，這次成功。測試再把 handler 換回 page_fault、把頁改回唯讀")
    lanes = [("uaccess_selftest", 100), ("CPU", 330), ("isr_handler", 520), ("wp_probe", 740)]
    for t, x in lanes:
        f.labeled(x - 90, 30, 180, 34, t, role="asm" if t != "CPU" else "cpu", title_cls="s-sm")
        f.path(f"M{x:g},66 L{x:g},320", arrow=False, dashed=True)
    msgs = [(100, 330, 92, "寫 *(0x40000000)"), (330, 520, 130, "#PF，err = 3，CR2 = 0x40000000"),
            (520, 740, 168, "exc_handlers[14] = wp_probe"), (740, 740, 206, None),
            (740, 520, 244, "回 1：修好了"), (520, 330, 274, "iret"), (330, 100, 304, "重新執行那條寫入：成功")]
    for x1, x2, y, t in msgs:
        if t is None:
            f.labeled(650, 190, 220, 34, "記下 err；pd_map 加上 W", role="c", title_cls="s-sm")
            continue
        f.line(x1, y, x2 + (6 if x2 < x1 else -6), y)
        f.text(min(x1, x2) + 10, y - 6, t, "s-sm")
    return figure(f, "例外 handler 回 1，CPU 就重新執行出事的指令。測試靠這個把「kernel 寫唯讀頁會 #PF」變成一行可以比對的輸出，而不是當機。")


# ---------------------------------------------------------------- 先檢查再用
def f_toctou():
    f = Fig("f-toctou", 300, "先檢查再用（check then use）的時間差：CPU 0 的 system call 檢查完使用者的範圍，到真的複製之前，"
            "如果同一個行程的另一條執行緒在 CPU 1 上把那一頁解除映射，CPU 0 的複製就在 kernel 裡 #PF。"
            "myVibeOS 只有一顆 CPU、使用者程式只有一條執行緒，這段時間沒有人能改它的頁表，所以成立；"
            "Linux 改成直接複製、#PF 時查 exception table 跳到修正碼回 -EFAULT")
    f.text(20, 26, "多核心、多執行緒的 kernel 會遇到的事（myVibeOS 不會）", "s-head")
    f.labeled(20, 44, 110, 36, "CPU 0", role="cpu", title_cls="s-sm")
    f.labeled(20, 104, 110, 36, "CPU 1", role="cpu", title_cls="s-sm")
    f.labeled(150, 44, 220, 36, "檢查範圍：都合格", role="c", title_cls="s-sm")
    f.labeled(560, 44, 320, 36, "複製：那一頁已經不在 → kernel #PF", role="bios", title_cls="s-sm")
    f.labeled(380, 104, 260, 36, "同一個行程的另一條執行緒：munmap", role="dev", title_cls="s-sm")
    f.line(374, 62, 556, 62, dashed=True)
    f.line(510, 100, 600, 84)
    f.path("M150,170 L880,170", arrow=True)
    f.text(820, 190, "時間", "s-sm")
    f.text(20, 222, "myVibeOS 為什麼可以先查再抄：一顆 CPU；使用者程式只有一條執行緒；", "s-sm")
    f.text(20, 246, "system call 期間沒有別人會改這個行程的頁表（pd_destroy 只發生在它結束之後）。", "s-sm")
    f.text(20, 276, "Linux：access_ok 只查位址範圍，真正的存取交給 #PF；出事的指令列在 exception table，handler 跳到修正碼。", "s-sm")
    return figure(f, "檢查和使用之間有一段時間，這段時間裡世界可能變了（TOCTOU）。前提成立就先查再抄，不成立就讓硬體在使用的那一刻查。")


FIGS = {"f-cr0": f_cr0, "f-wp": f_wp, "f-loader": f_loader, "f-share": f_share, "f-layers": f_layers,
        "f-bits": f_bits, "f-range": f_range, "f-chunk": f_chunk, "f-probe": f_probe, "f-toctou": f_toctou}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        for k in sys.argv[1:]:
            print(FIGS[k]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
