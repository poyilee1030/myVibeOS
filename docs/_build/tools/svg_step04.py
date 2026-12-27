#!/usr/bin/env python3
"""寫作用：產生 Step 4 章裡的機制圖，寫進 docs/_build/src/step04.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step04.py          # 全部重寫進原稿
      python3 docs/_build/tools/svg_step04.py f-bss    # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step04.body.html"


# ---------------------------------------------------------------- C 之前誰準備什麼
def f_prereq():
    f = Fig("f-prereq", 290, "C 程式開始前的五個假設，左欄是 Linux 上誰負責、右欄是 myVibeOS 誰負責：堆疊由作業系統給，這裡是 stage2.S 設 ESP 為 0x90000；"
            ".bss 為 0 由作業系統或 crt0 負責，這裡是 stage2.S 用 rep stosb 清；從某個函式照呼叫慣例開始，平常是 crt0 呼叫 main，這裡是 call kernel_main；"
            "程式在 linker 算好的位址，平常是載入器照 ELF 放，這裡是 Stage 1 讀到 0x7E00；標準函式庫平常是 libc，這裡沒有")
    rows = [("有一個能用的堆疊", "作業系統建 process 時給", "stage2.S：ESP = 0x90000", "#trampoline"),
            (".bss 一開始是 0", "作業系統對應零頁、crt0 清", "stage2.S：rep stosb", "#trampoline"),
            ("從一個函式開始、照呼叫慣例", "crt0 呼叫 main(argc, argv)", "stage2.S：call kernel_main", "#cdecl"),
            ("程式在 linker 算好的位址", "載入器照 ELF 檔頭放", "Stage 1 讀到 0x7E00", "#layout"),
            ("有標準函式庫", "libc", "沒有：outb 都自己寫", "#kernel")]
    f.ctext(150, 24, "C 的假設", "s-head")
    f.ctext(440, 24, "Linux 上誰負責", "s-head")
    f.ctext(730, 24, "myVibeOS 誰負責", "s-head")
    for i, (a, b, c, href) in enumerate(rows):
        y = 36 + i * 48
        f.labeled(20, y, 260, 40, a, role="c")
        f.line(280, y + 20, 308, y + 20, arrow=False)
        f.labeled(310, y, 260, 40, b, role="host", title_cls="s-sm")
        f.line(570, y + 20, 598, y + 20)
        last = i == 4
        f.labeled(600, y, 280, 40, c, role=None if last else "asm", dashed=last, href=href,
                  title_cls="s-key" if not last else "s-sm")
    f.text(20, 282, "前三件是 Stage 2 的組語在 call 之前做完的；方框可以點，跳到講它的小節。", "s-sm")
    return figure(f, "一般程式的 <code>main</code> 被呼叫之前，作業系統和 crt0 已經做完右邊那些事。裸機上沒有人做，Stage 2 要自己來。")


# ---------------------------------------------------------------- linker 怎麼排
def f_sections():
    f = Fig("f-sections", 330, "左邊兩個目的檔：stage2.o 有 .text.boot，kernel.o 有 .text、.rodata、.comment、.eh_frame。"
            "stage2.ld 讓 .text.boot 排第一、在 0x7E00；接著 .text，kernel_main 在 0x7F20；.rodata 在 0x7F6C、44 bytes；"
            ".bss 前後各定義 __bss_start 與 __bss_end，這一步兩個都是 0x7F98，.bss 是空的；.comment 與 .eh_frame 被 /DISCARD/ 丟掉")
    f.text(20, 24, "目的檔", "s-head")
    f.box(20, 36, 230, 70, role="asm")
    f.text(30, 56, "stage2.o", "s-key")
    f.labeled(30, 64, 210, 32, ".text.boot（_stage2…）", role="asm", title_cls="s-sm")
    f.box(20, 120, 230, 170, role="c")
    f.text(30, 140, "kernel.o", "s-key")
    for i, (sec, discard) in enumerate([(".text（kernel_main）", False), (".rodata（字串）", False),
                                         (".comment（gcc 版本）", True), (".eh_frame（例外表）", True)]):
        f.labeled(30, 148 + i * 34, 210, 28, sec, role=None if discard else "c", title_cls="s-sm", dashed=discard,
                  faint=discard)
    f.text(450, 24, "stage2.ld 排出來的記憶體（nm、objdump -h 讀到的）", "s-head")
    rows = [("0x7E00", ".text.boot", "_stage2：Stage 1 跳到這裡", "asm", 40),
            ("0x7E3C", "", "protected_mode_entry", "asm", 30),
            ("0x7F20", ".text", "kernel_main", "c", 40),
            ("0x7F6C", ".rodata", "44 bytes：\"[C] kernel_main…\"", "c", 34),
            ("0x7F98", ".bss", "__bss_start = __bss_end：空的", None, 26)]
    y = 40
    for addr, sec, note, role, h in rows:
        f.box(450, y, 150, h, role=role, rx=2, dashed=role is None, faint=role is None)
        f.text(458, y + h / 2 + 4, addr, "s-mono")
        f.text(592, y + h / 2 + 4, sec, "s-key", anchor="end")
        f.text(612, y + h / 2 + 4, note, "s-sm")
        y += h + 4
    f.labeled(450, 250, 150, 40, "/DISCARD/", "丟掉", role=None, dashed=True, title_cls="s-key")
    f.path("M240,77 H330 V60 H446")
    f.path("M240,162 H350 V138 H446")
    f.path("M240,196 H370 V179 H446")
    f.path("M240,230 H390 V270 H446", dashed=True)
    f.path("M240,264 H390", arrow=False, dashed=True)
    f.text(20, 320, "第 26 行先放 *(.text.boot)，0x7E00 才保證是 _stage2；第 34、37 行在 .bss 前後取名字，組語就能拿到要清的範圍。", "s-sm")
    return figure(f, "linker script 決定誰排第一、哪些 section 被丟掉。少了 <code>.text.boot</code> 這條規則，0x7E00 放的是不是 <code>_stage2</code> 就只能靠指令列的順序碰運氣。")


# ---------------------------------------------------------------- 0x7E00 還是 0x100000
def f_where():
    f = Fig("f-where", 270, "上：repo 的做法，Stage 1 在 real mode 用 int 0x13 直接把整塊讀到 0x7E00，組語與 C 連成一塊，一步到位。"
            "下：放在 1 MB 的做法，real mode 的 ES:BX 一般寫不到 1 MB 以上，要先讀到低位址、切到 protected mode 之後再複製到 0x100000，"
            "兩個映像之間還要約定進入點位址")
    f.text(20, 24, "repo：放在 0x7E00", "s-head")
    f.labeled(20, 36, 180, 46, "磁碟第 2 個磁區起", role="dev")
    f.line(200, 59, 258, 59)
    f.ctext(229, 50, "int 0x13", "s-key")
    f.labeled(260, 36, 260, 46, "0x7E00：Stage 2＋kernel 一塊", "call kernel_main 由 linker 填", role="asm")
    f.text(540, 54, "一次讀、不用複製", "s-sm")
    f.text(540, 72, "限制：只讀第一圈（Step 2）", "s-sm")
    f.text(20, 126, "ROADMAP 寫的：放在 0x100000（1 MB）", "s-head")
    f.labeled(20, 138, 180, 46, "磁碟", role="dev", dashed=True)
    f.line(200, 161, 258, 161)
    f.ctext(229, 152, "int 0x13", "s-key")
    f.labeled(260, 138, 180, 46, "先讀到低位址", "real mode 寫不到 1 MB 以上", role="asm", dashed=True)
    f.line(440, 161, 488, 161)
    f.ctext(464, 152, "切模式", "s-sm")
    f.labeled(490, 138, 170, 46, "protected mode", "再複製一次", role="asm", dashed=True)
    f.line(660, 161, 708, 161)
    f.labeled(710, 138, 170, 46, "0x100000：kernel", "另一個映像", role="c", dashed=True)
    f.text(20, 214, "還要約定 kernel 的進入點位址；GRUB、Linux（Multiboot）是這個慣例。", "s-sm")
    f.text(20, 240, "repo 沒有記錄選 0x7E00 的理由；這是事後對照。kernel 長到一圈放不下時，這個設計要跟著改。", "s-sm")
    return figure(f, "自己寫 bootloader、kernel 又很小的時候，0x7E00 少了一次複製和一個約定。代價是 kernel 的大小被 Stage 1 讀得到的範圍綁住。")


# ---------------------------------------------------------------- trampoline
def f_trampoline():
    f = Fig("f-trampoline", 340, "32-bit 進入點的三件事：段暫存器載入 0x10、ESP 設成 0x90000；cld 之後 EDI 是 __bss_start 0x7F98、"
            "ECX 是 __bss_end 減 __bss_start 等於 0，rep stosb 一次都不做；call kernel_main 的機器碼是 e8 9a 00 00 00，"
            "0x7E86 加 0x9A 等於 0x7F20。右邊的記憶體：0x7E00 到 0x8DFF 是 Stage 1 讀進來的 8 個磁區，堆疊從 0x90000 往下長，"
            "0x9FC00 起是 EBDA，0xA0000 起是顯示記憶體")
    f.labeled(20, 20, 400, 50, "① 段暫存器 = 0x10、ESP = 0x90000", "第 86–92 行", role="asm", title_cls="s-key")
    f.line(220, 70, 220, 88)
    f.labeled(20, 90, 400, 60, "② cld；EDI = 0x7F98；ECX = 0x7F98 − 0x7F98 = 0", "rep stosb：重複 ECX 次「寫 0、EDI 加 1」（第 112–117 行）",
              role="asm", title_cls="s-key")
    f.line(220, 150, 220, 168)
    f.labeled(20, 170, 400, 60, "③ call kernel_main", "第 120 行", role="asm", title_cls="s-key")
    f.text(20, 256, "0x7E81：e8 9a 00 00 00", "s-key")
    f.text(20, 276, "下一條指令 0x7E86 + 0x9A = 0x7F20 = kernel_main", "s-sm")
    f.text(20, 294, "（e8 是相對呼叫，0x9A 是 linker 算的距離）", "s-sm")
    f.text(20, 324, "kernel_main 返回的話，接到 cli；hlt 迴圈（第 123–125 行）。", "s-sm")
    # memory column
    mx = 560
    f.text(mx, 24, "記憶體（不照比例）", "s-head")
    regs = [("0xA0000", "顯示記憶體", "dev", 30), ("0x9FC00", "EBDA（BIOS）", "bios", 30),
            ("0x90000", "堆疊頂端 ESP", None, 26), ("", "堆疊往下長，約 500 KB", None, 90),
            ("0x8E00", "8 個磁區的結尾", None, 20), ("0x7E00", "Stage 2＋kernel", "asm", 50)]
    y = 40
    for addr, nm, role, h in regs:
        f.text(mx - 8, y + h / 2 + 4, addr, "s-mono", anchor="end")
        f.box(mx, y, 200, h, role=role, rx=2, dashed=role is None, faint=role is None)
        f.ctext(mx + 100, y + h / 2 + 4, nm, "s-lbl" if role else "s-sm")
        y += h + 4
    f.line(mx + 180, 138, mx + 180, 222)
    return figure(f, "呼叫 C 之前的三件事都在這裡。這一步的 <code>.bss</code> 是空的，所以 <code>rep stosb</code> 一次都不做；堆疊放在載入範圍和 BIOS 的區域之間。")


# ---------------------------------------------------------------- 不清 .bss 的實驗
def f_bss():
    f = Fig("f-bss", 300, "實驗的時間軸：開機前 -device loader 把 0x10000 起的 64 KB 填成 0xFF，重置當下 0x16A20 是 0xFF；"
            "SeaBIOS 在 POST 時把低位記憶體清掉，兩秒後同一個位址是 0；Stage 1 只讀到 0x8DFF，.bss 從 0x7FC0 到 0x17FC0；"
            "拿掉 rep stosb 之後 big[60000] 照樣是 0，印出 Z。所以在 QEMU 上測不出不清 .bss 的錯")
    steps = [("開機前", "loader 填 0xFF", "0x10000 起 64 KB", "host"), ("重置當下（-S）", "xp 0x16A20", "0xff 0xff 0xff 0xff", "cpu"),
             ("SeaBIOS POST", "清低位記憶體", "（post.c 的 startBoot）", "bios"), ("開機兩秒後", "xp 0x16A20", "0x00 0x00 0x00 0x00", "cpu"),
             ("kernel 讀 big[60000]", "沒清 .bss", "印出 Z（= 0）", "c")]
    for i, (t, a, b, r) in enumerate(steps):
        x = 20 + i * 176
        f.labeled(x, 40, 160, 46, t, a, role=r)
        f.ctext(x + 80, 106, b, "s-key" if "0x" in b or "Z" in b else "s-sm")
        if i < 4:
            f.line(x + 160, 63, x + 174, 63)
    f.text(20, 26, "拿掉 rep stosb、加一個 64 KB 的 big[]，看它是不是 0", "s-head")
    # memory bar
    f.text(20, 148, "位址（照比例，0x7E00 到 0x18000）", "s-head")
    lo, hi, X0, W = 0x7E00, 0x18000, 20, 860
    def X(a):
        return X0 + (a - lo) / (hi - lo) * W
    f.box(X(0x7E00), 164, X(0x8E00) - X(0x7E00), 34, role="asm", rx=2)
    f.box(X(0x7FC0), 210, X(0x17FC0) - X(0x7FC0), 34, role="c", rx=2, faint=True)
    f.ctext((X(0x7FC0) + X(0x17FC0)) / 2, 232, ".bss：big[65536]，0x7FC0–0x17FC0", "s-sm")
    f.text(X(0x8E00) + 6, 186, "← Stage 1 讀進來的 8 個磁區只到 0x8DFF", "s-sm")
    f.box(X(0x10000), 164, X(0x18000) - X(0x10000) - 1, 34, role="host", rx=2, dashed=True, faint=True)
    f.ctext((X(0x10000) + X(0x18000)) / 2, 186, "loader 填 0xFF 的範圍", "s-sm")
    x16 = X(0x16A20)
    f.line(x16, 258, x16, 246)
    f.text(x16, 274, "0x16A20 = big[60000]", "s-mono", anchor="middle")
    f.text(20, 294, ".bss 大部分在載入範圍之外：那裡的值完全看 BIOS 留下什麼。", "s-sm")
    return figure(f, "這個實驗證明的是「在 QEMU 上測不出來」，不是「不用清」。替你清掉記憶體的是 SeaBIOS，換一個韌體或實體機器就不一定了。")


# ---------------------------------------------------------------- kernel.c 寫 VGA 與 outb
def f_kernelio():
    f = Fig("f-kernelio", 290, "左：vga[i] 等於屬性 0x0F 左移 8 位、OR 字元。一格 16 bits，高 byte 是屬性、低 byte 是字元；x86 是 little-endian，"
            "記憶體裡先放字元、再放屬性，和 Step 3 的組語寫法相同。VGA_MEM 加 80 跳過一整列，從第 2 列開始寫。"
            "右：outb 的 inline asm，限制字 a 讓 val 放 AL，限制字 Nd 讓 port 放 DX 或當 0 到 255 的立即數，volatile 不讓編譯器刪掉")
    f.text(20, 24, "vga[i] = (0x0F << 8) | 'C'（第 48 行）", "s-head")
    f.labeled(20, 38, 120, 40, "0x0F", "高 byte：屬性", role="c", title_cls="s-key")
    f.labeled(144, 38, 120, 40, "0x43 'C'", "低 byte：字元", role="c", title_cls="s-key")
    f.text(278, 64, "= 0x0F43", "s-key")
    f.text(20, 104, "寫進記憶體（little-endian，低 byte 在前）", "s-sm")
    f.labeled(20, 112, 120, 40, "43", "字元（低位址）", role="dev", title_cls="s-key")
    f.labeled(144, 112, 120, 40, "0F", "屬性", role="dev", title_cls="s-key")
    f.text(20, 170, "位址：0xB8000 + 160 + 2i", "s-mono")
    f.text(20, 188, "VGA_MEM + VGA_COLS：指標加 80 = 跳過 80 格", "s-sm")
    f.text(20, 206, "（每格 2 bytes，160 bytes），第 2 列，不蓋掉 [PM]", "s-sm")
    # screen sketch
    f.box(20, 216, 360, 60, role="dev", rx=3)
    f.text(30, 238, "[PM] 32-bit protected mode active!", "s-mono")
    f.text(30, 262, "[C] kernel_main running -- we are in C now!", "s-mono")
    # outb
    x = 440
    f.text(x, 24, "outb：C 沒有 I/O 指令，用 inline asm（第 28–30 行）", "s-head")
    f.labeled(x, 38, 440, 40, '__asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));', role="c", title_cls="s-mono")
    parts = [('"a"(val)', "val 放進 AL（outb 規定來源是 AL）"), ('"Nd"(port)', "port 放 DX，或是 0–255 的立即數"),
             ("volatile", "有副作用；沒有輸出的 asm 本來就不會被刪"), ("%0、%1", "依序代換成 AL 與 DX（或立即數）")]
    for i, (k, v) in enumerate(parts):
        y = 98 + i * 40
        f.labeled(x, y, 130, 32, k, role="c", title_cls="s-key")
        f.text(x + 142, y + 21, v, "s-sm")
    f.text(x, 270, "編出來就是 outb %al, %dx（port 0x3F8 大於 255，所以放 DX）", "s-sm")
    return figure(f, "C 寫硬體的兩種方式：VGA 是對一個 <code>volatile</code> 指標賦值，COM1 是用 inline asm 包一條 <code>outb</code>。<a href=\"step05.html\">Step 5</a> 把它們整理成驅動。")


# ---------------------------------------------------------------- 同一個數字寫兩次
def f_sectors():
    f = Fig("f-sectors", 240, "Makefile 的 STAGE2_SECTORS 等於 8，boot.S 的 KERNEL_SECTORS 也等於 8。連出來的內容 408 bytes，"
            "不到 8 乘 512 等於 4096 就補零到剛好 4096，超過就報錯；Stage 1 讀 8 個磁區，從 0x7E00 讀到 0x8DFF。"
            "兩個 8 沒有程式檢查是否一致，靠註解提醒")
    f.labeled(20, 30, 260, 50, "Makefile：STAGE2_SECTORS = 8", "第 51 行", role="host", title_cls="s-key")
    f.labeled(20, 150, 260, 50, "boot.S：KERNEL_SECTORS = 8", "第 36 行", role="asm", title_cls="s-key")
    f.raw('<path d="M150,80 V146" fill="none" stroke="var(--c-bios)" stroke-width="1.5" stroke-dasharray="5 4"/>')
    f.text(160, 120, "必須相同：只靠兩邊的註解提醒，", "s-sm")
    f.text(160, 138, "改一邊忘了另一邊，建置照樣成功", "s-sm")
    # padding bar
    x0, W = 340, 520
    f.text(x0, 24, "stage2.bin（照比例）", "s-head")
    w1 = W * 408 / 4096
    f.box(x0, 36, w1, 40, role="asm", rx=2)
    f.box(x0 + w1, 36, W - w1, 40, rx=2, dashed=True, faint=True)
    f.ctext(x0 + w1 / 2, 61, "408", "s-key")
    f.ctext(x0 + w1 + (W - w1) / 2, 61, "truncate 補零到 4096 bytes（8 個磁區）", "s-sm")
    f.text(x0, 98, "超過 8 × 512 就 ERROR，叫你兩邊一起調大（第 93–97 行）", "s-sm")
    f.labeled(x0, 150, W, 50, "Stage 1：int 0x13 讀 8 個磁區", "0x7E00–0x8DFF，正好是上面那 4096 bytes", role="asm")
    f.line(x0 + W / 2, 78, x0 + W / 2, 146)
    f.text(20, 230, "Step 2 的缺口（stage2.bin 和讀取數對不上）補了一半：大小對齊了，但兩個數字仍要人工同步。", "s-sm")
    return figure(f, "補零讓「映像有多大」和「Stage 1 讀多少」一致。剩下的風險在這張圖左邊：同一個數字寫在兩個檔案裡。")


FIGS = {"f-prereq": f_prereq, "f-sections": f_sections, "f-where": f_where, "f-trampoline": f_trampoline,
        "f-bss": f_bss, "f-kernelio": f_kernelio, "f-sectors": f_sectors}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
