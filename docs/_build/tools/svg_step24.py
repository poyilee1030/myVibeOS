#!/usr/bin/env python3
"""寫作用：產生 Step 24 章裡的機制圖，寫進 docs/_build/src/step24.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step24.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step24.py f-stack    # 只印一張

這一章的顏色：紫（c）= kernel，綠（dev）= ring 3 的程式，藍綠（asm）= 參數與資料，橘（bios）= 出錯或碰不得的地方。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step24.body.html"


def curve(f, x1, y1, x2, y2, bend, dashed=False):
    """從 (x1,y1) 彎到 (x2,y2)：控制點往右（或左）bend"""
    f.path(f"M{x1:g},{y1:g} C{x1 + bend:g},{y1:g} {x2 + bend:g},{y2:g} {x2:g},{y2:g}", dashed=dashed)


# ---------------------------------------------------------------- 一次 wc 的旅程
def f_journey():
    f = Fig("f-journey", 372, "打 wc notes.txt 之後的旅程，三條泳道：上面是 shell（ring 3），中間是 kernel，下面是 WC.ELF（ring 3）。"
            "shell 切參數、呼叫 spawnv；kernel 先把 argv 抄進自己的 heap，換到新程式的 CR3 把它排進堆疊；"
            "WC.ELF 的 crt0 從堆疊拿到 argc 與 argv、呼叫 main，main 開檔、讀、數、印；exit 之後 shell 的 wait 收到結束碼")
    lanes = [(20, "SHELL.ELF · ring 3"), (138, "kernel · ring 0"), (256, "WC.ELF · ring 3")]
    for y, name in lanes:
        f.raw(f'<rect x="10" y="{y}" width="880" height="104" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
        f.text(20, y + 17, name, "s-head")
    f.labeled(20, 50, 190, 54, "① 切成 argv", sub="{ \"wc\", \"notes.txt\", 0 }", role="dev", sub_cls="s-mono")
    f.labeled(140, 168, 190, 54, "② sys_spawn", sub="argv 抄進 kernel 的 heap", role="c")
    f.labeled(362, 168, 200, 54, "③ elf_load", sub="換 CR3、排進新的堆疊", role="c")
    f.labeled(362, 286, 160, 54, "④ crt0", sub="esp → argc、argv", role="dev")
    f.labeled(552, 286, 200, 54, "⑤ main(2, argv)", sub="open、read、數、write", role="dev")
    f.labeled(700, 168, 180, 54, "⑥ exit、收掉它", sub="頁全部還掉（含 heap）", role="c")
    f.labeled(700, 50, 180, 54, "⑦ wait 返回", sub="印下一個提示字元", role="dev")
    f.box(230, 62, 440, 30, "dev", dashed=True, faint=True)
    f.ctext(450, 81, "shell 在 wait 裡等", "s-sm")
    f.line(180, 104, 210, 166)
    f.line(330, 195, 360, 195)
    f.line(442, 222, 442, 284)
    f.line(522, 313, 550, 313)
    f.line(740, 286, 776, 224)
    f.line(790, 168, 790, 106)
    return figure(f, "參數要過兩道牆：shell → kernel → 新程式。② 在舊的位址空間裡讀，③ 在新的位址空間裡寫。這一章的圖：綠色是 ring 3 的程式、紫色是 kernel、藍綠是參數與資料、橘色是出錯或碰不得的地方。")


# ---------------------------------------------------------------- shell 怎麼決定
def f_dispatch():
    f = Fig("f-dispatch", 330, "shell 拿到一行之後：先查內建指令表，有就直接呼叫函式；沒有就把名字補上 .ELF、呼叫 spawnv。"
            "回傳 pid 就 wait 它；-2 或 -36 表示磁碟上沒有這個檔，印 unknown command；其他負數印 cannot run")
    f.labeled(20, 30, 170, 50, "argv[0]", sub="wc、foo、echo …", role="asm", sub_cls="s-mono")
    f.labeled(240, 30, 200, 50, "在指令表裡嗎？", role="dev")
    f.labeled(500, 30, 380, 50, "呼叫 shell 自己的函式（沒有新行程）", role="dev")
    f.text(480, 98, "help echo clear uptime mem sleep ps run ls reboot rm exit", "s-mono")
    f.line(190, 55, 238, 55)
    f.line(440, 55, 498, 55)
    f.text(456, 48, "在", "s-sm")
    f.labeled(240, 130, 200, 50, "補上 .ELF", sub="wc → WC.ELF", role="dev", sub_cls="s-mono")
    f.line(340, 80, 340, 128)
    f.text(350, 110, "不在", "s-sm")
    f.labeled(500, 130, 200, 50, "spawnv(name, argv)", role="c", title_cls="s-key")
    f.line(440, 155, 498, 155)
    outs = [(30, "pid（> 0）", "wait 到它結束", "dev"), (320, "-2、-36", "foo: unknown command", "bios"),
            (610, "-8、-12", "notes.txt: cannot run (-8)", "bios")]
    for x, a, b, role in outs:
        f.labeled(x, 246, 260, 54, a, sub=b, role=role, title_cls="s-key", sub_cls="s-mono")
        f.path(f"M600,180 L600,214 L{x + 130},214 L{x + 130},244")
    return figure(f, "cat 與 wc 不是 shell 的一部分：shell 只負責找到檔案、把 argv 交出去。加新指令只要在磁碟上多放一個檔。")


# ---------------------------------------------------------------- 兩個位址空間
def f_twocr3():
    f = Fig("f-twocr3", 400, "同一個虛擬位址在兩份 page directory 裡是不同的頁框。左邊是 shell 的位址空間，argv 與字串在它的頁裡；"
            "右邊是新程式的位址空間，一開始堆疊是空的；中間是兩邊都看得到的 kernel heap。"
            "第一步在 shell 的 CR3 底下把字串抄進 kernel heap，第二步換成新程式的 CR3，從 kernel heap 抄進新堆疊。直接從左邊抄到右邊做不到")
    f.text(20, 24, "CR3 = shell 的 page directory", "s-head")
    f.text(620, 24, "CR3 = 新程式的 page directory", "s-head")
    f.box(20, 36, 260, 190, "dev")
    f.text(34, 58, "使用者區 0x40000000 起", "s-sm")
    f.labeled(36, 72, 228, 40, "argv[] = { ptr, ptr, 0 }", role="asm", title_cls="s-mono")
    f.labeled(36, 122, 228, 40, "line[] \"args\\0one\\0\"", role="asm", title_cls="s-mono")
    f.text(34, 188, "0x403ff000 → shell 自己的堆疊頁", "s-mono")
    f.text(34, 210, "（頁框 A）", "s-sm")
    f.box(620, 36, 260, 190, "dev")
    f.text(634, 58, "使用者區 0x40000000 起", "s-sm")
    f.labeled(636, 72, 228, 40, "argc、argv[]、0", role="asm", title_cls="s-mono")
    f.labeled(636, 122, 228, 40, "\"args\\0one\\0\"", role="asm", title_cls="s-mono")
    f.text(634, 188, "0x403ff000 → 新程式的堆疊頁", "s-mono")
    f.text(634, 210, "（頁框 B）", "s-sm")
    f.path("M282,92 L618,92", dashed=True)
    f.ctext(450, 84, "✗ 直接抄：同一時間只看得到一邊", "s-sm")
    f.box(20, 262, 860, 116, "c")
    f.text(290, 284, "kernel 的 heap（0xE0000000 起）：每一份 page directory 都指到同一批頁", "s-sm")
    f.labeled(290, 298, 320, 62, "struct exec_args", sub="argc = 2 · off = 0, 5 · text = \"args\\0one\\0\"", role="asm",
              title_cls="s-key", sub_cls="s-mono")
    f.path("M250,164 L250,330 L286,330")
    f.text(262, 250, "① args_from_user", "s-key")
    f.path("M612,330 L850,330 L850,166")
    f.text(840, 250, "② push_args", "s-key", anchor="end")
    return figure(f, "kernel heap 是中繼站：它在兩份 page directory 裡都看得到，所以抄兩次，中間換一次 CR3。")


# ---------------------------------------------------------------- 堆疊頁的頂端
def f_stack():
    f = Fig("f-stack", 392, "args one 這個程式剛開始跑時的堆疊頂端，位址都是實際印出來的：esp = 0x403fffe0 指著 argc = 2；"
            "0x403fffe4 是 argv[0]，值 0x403ffff7，指到字串 args；0x403fffe8 是 argv[1]，值 0x403ffffc，指到字串 one；"
            "0x403fffec 是 0，表示 argv 到此為止；0x403ffff0 到 f6 是對齊的空隙；字串一直排到堆疊頁的頂 0x40400000")
    rows = [("0x403fffec", "argv[2] = 0（陣列的結尾）", "", "asm"), ("0x403fffe8", "argv[1] = 0x403ffffc", "", "asm"),
            ("0x403fffe4", "argv[0] = 0x403ffff7", "", "asm"), ("0x403fffe0", "argc = 2", "", "c")]
    f.text(20, 24, "高位址", "s-sm")
    f.text(20, 380, "低位址：之後的 push、函式呼叫往這邊長", "s-sm")
    # 字串那 16 bytes 一格一格畫
    f.text(20, 66, "0x403ffff0", "s-mono")
    chars = ["·"] * 7 + ["a", "r", "g", "s", "\\0", "o", "n", "e", "\\0"]
    for i, ch in enumerate(chars):
        role = None if i < 7 else ("asm" if i < 12 else "dev")
        f.labeled(110 + i * 46, 44, 42, 36, ch, role=role, title_cls="s-key" if i >= 7 else "s-sm", faint=i < 7)
        f.ctext(131 + i * 46, 96, "f" + "0123456789abcdef"[i], "s-mono")
    f.ctext(271, 34, "對齊用的空隙（7 bytes）", "s-sm")
    f.text(884, 122, "堆疊頁的頂：0x40400000", "s-sm", anchor="end")
    for i, (addr, body, note, role) in enumerate(rows):
        y = 140 + i * 52
        f.text(20, y + 26, addr, "s-mono")
        f.labeled(110, y, 300, 44, body, role=role, title_cls="s-key")
        if note:
            f.text(424, y + 26, note, "s-sm")
    # 指標箭頭
    f.path("M412,212 C700,212 685,150 685,104")
    f.path("M412,264 C520,264 455,160 455,104")
    f.text(600, 212, "argv[1] → \"one\"", "s-sm")
    f.text(470, 250, "argv[0] → \"args\"", "s-sm")
    f.path("M520,318 L416,318")
    f.text(530, 322, "進入 _start 時的 esp（16 的倍數）", "s-lbl")
    return figure(f, "main 的兩個參數在第一條指令之前就在記憶體裡了：argc 是一個數字，argv 是「esp + 4」這個位址。")


# ---------------------------------------------------------------- crt0
def f_crt0():
    f = Fig("f-crt0", 372, "crt0 怎麼把 kernel 排好的堆疊變成 C 的函式參數，三個時間點：進入 _start 時 esp 指在 0x403fffe0 的 argc；"
            "空 8 bytes、推 argv 與 argc 之後 esp 是 0x403fffd0，仍然是 16 的倍數；call main 再推返回位址，"
            "main 照 cdecl 從 esp + 4 拿 argc、esp + 8 拿 argv")
    addrs = ["e4", "e0", "dc", "d8", "d4", "d0", "cc"]
    cols = [("① 進入 _start", {"e4": ("argv[0]", "asm"), "e0": ("argc = 2", "c")}, "e0"),
            ("② pushl %edx、pushl %eax", {"e4": ("argv[0]", "asm"), "e0": ("argc = 2", "c"), "dc": ("（空）", None),
             "d8": ("（空）", None), "d4": ("argv = 0x403fffe4", "asm"), "d0": ("argc = 2", "c")}, "d0"),
            ("③ call main 之後", {"e4": ("argv[0]", "asm"), "e0": ("argc = 2", "c"), "dc": ("（空）", None),
             "d8": ("（空）", None), "d4": ("argv = 0x403fffe4", "asm"), "d0": ("argc = 2", "c"),
             "cc": ("返回位址", "cpu")}, "cc")]
    for r, a in enumerate(addrs):
        f.text(20, 66 + r * 40, "0x403fff" + a, "s-mono")
    for c, (title, cells, esp) in enumerate(cols):
        x = 120 + c * 262
        f.text(x, 28, title, "s-head")
        for r, a in enumerate(addrs):
            y = 44 + r * 40
            if a in cells:
                t, role = cells[a]
                f.labeled(x, y, 178, 34, t, role=role, title_cls="s-mono", faint=role is None)
            else:
                f.box(x, y, 178, 34, dashed=True, faint=True)
            if a == esp:
                f.line(x + 214, y + 17, x + 182, y + 17)
                f.text(x + 218, y + 21, "esp", "s-key")
    f.text(382, 348, "main 看到的（cdecl）：4(%esp) = argc、8(%esp) = argv", "s-lbl")
    return figure(f, "_start 不是被 call 的，堆疊上沒有返回位址；crt0 補上 C 期待的樣子，再 call main。")


# ---------------------------------------------------------------- 兩層
def f_layers():
    f = Fig("f-layers", 330, "使用者 heap 的兩層：程式呼叫 malloc 與 free，大部分在 ring 3 的 malloc.c 裡就解決，把已經有的頁切成小塊；"
            "不夠的時候才呼叫 sbrk 進 kernel，一次要整頁；kernel 只管頁：配頁框、清 0、映射，不知道有哪些小塊")
    f.box(20, 20, 620, 178, "dev")
    f.text(34, 42, "ring 3：同一個程式裡", "s-head")
    f.labeled(40, 56, 170, 48, "你的程式", sub="malloc(10)、free(p)", role="dev", sub_cls="s-mono")
    f.labeled(290, 56, 330, 48, "user/malloc.c", sub="找空塊、切、合併：不進 kernel", role="asm")
    f.line(210, 80, 288, 80)
    sizes = [(60, "10"), (110, "100"), (74, "32"), (320, "空著的一塊")]
    x = 40
    for w, t in sizes:
        f.labeled(x, 132, w, 40, t, role="asm" if t != "空著的一塊" else None, title_cls="s-sm", faint=t == "空著的一塊")
        x += w + 4
    f.text(40, 190, "已經要到的頁，切成大小不同的塊", "s-sm")
    f.box(20, 240, 620, 72, "c")
    f.text(34, 262, "ring 0：kernel", "s-head")
    f.labeled(290, 252, 330, 48, "sys_sbrk → brk_grow", sub="配頁框、清 0、映射，一頁 4096 bytes", role="c")
    f.line(455, 200, 455, 250)
    f.text(465, 226, "不夠才 int 0x80：sbrk(4096 × n)", "s-key")
    f.text(664, 60, "零售：", "s-lbl")
    f.text(664, 82, "幾 bytes 到幾 KB，", "s-sm")
    f.text(664, 102, "在程式自己裡面就解決", "s-sm")
    f.text(664, 268, "批發：", "s-lbl")
    f.text(664, 290, "整頁整頁，要換到 ring 0", "s-sm")
    return figure(f, "分工和 Step 9 的 PMM、Step 11 的 kmalloc 一樣，只是這次兩層之間隔著 system call。")


# ---------------------------------------------------------------- 使用者區的 4 MB
def f_space():
    f = Fig("f-space", 300, "HEAP.ELF 的 4 MB 使用者區：0x40000000 是 text 一頁（唯讀），0x40001000 是 .bss 一頁，"
            "0x40002000 起是 heap，malloc 之後 break 在 0x40006000；中間一大段沒有映射；0x403fe000 那一頁永遠不映射；"
            "0x403ff000 是堆疊頁，到 0x40400000 為止。sbrk 把 break 往右推，最遠到 0x403fe000")
    y, h = 70, 62
    segs = [(20, 90, "text", "r-x", "dev", False), (110, 90, ".bss", "rw-", "dev", False),
            (200, 190, "heap（4 頁）", "rw-，要來時全是 0", "asm", False),
            (390, 280, "沒有映射", "一碰就 #PF", None, True), (670, 90, "空一頁", "不准用", "bios", True),
            (760, 120, "堆疊", "rw-", "dev", False)]
    for x, w, a, b, role, faint in segs:
        f.labeled(x, y, w, h, a, sub=b, role=role, faint=faint, dashed=faint)
    marks = [(20, "0x40000000"), (110, "…1000"), (200, "0x40002000"), (390, "0x40006000"), (670, "0x403fe000"), (760, "…f000")]
    for x, t in marks:
        f.raw(f'<line class="axis" x1="{x}" y1="{y + h}" x2="{x}" y2="{y + h + 12}"/>')
        f.text(x, y + h + 26, t, "s-mono")
    f.text(880, y + h + 44, "0x40400000", "s-mono", anchor="end")
    f.text(200, 34, "起點 = 程式段結尾之後的第一頁", "s-sm")
    f.line(230, 42, 204, 66)
    f.text(396, 34, "break", "s-key")
    f.line(390, 40, 390, 66)
    f.line(394, 54, 500, 54)
    f.text(508, 58, "sbrk(n)：往右推 n bytes", "s-sm")
    f.line(760, 54, 700, 54)
    f.text(706, 34, "堆疊往左長", "s-sm")
    f.text(20, 210, "sbrk 的三種結果", "s-head")
    f.labeled(20, 224, 270, 50, "第一次 sbrk(4096) = 0x40002000", sub="回傳原本的 break：新空間從那裡開始", role="c", title_cls="s-mono")
    f.labeled(310, 224, 270, 50, "sbrk(0) = 0x40006000", sub="只問現在在哪裡", role="c", title_cls="s-mono")
    f.labeled(600, 224, 280, 50, "sbrk(4 MB) = -12", sub="會超過 0x403fe000：什麼都不做", role="bios", title_cls="s-mono")
    return figure(f, "heap 從左往右、堆疊從右往左，中間那一頁故意空著：堆疊一點一點長過頭會撞到 #PF；一次宣告很大的陣列則可能整個跳過去。")


# ---------------------------------------------------------------- malloc 的五個時刻
def f_blocks():
    f = Fig("f-blocks", 420, "HEAP.ELF 的第一頁在五個時刻的樣子，一塊等於 16 bytes 標頭加資料，位移都是實測：malloc 10、100、32 拿到 +16、+48、+176；"
            "還掉中間那塊、再要 50，拿回 +48，後面切出 32 bytes 的空塊；還掉 32 的那塊，前後三塊空的併成一塊；"
            "全部還掉變回一塊 4080；再要 3000，從 +16 開始")
    sc = 3.0

    def row(y, title, blocks, end_label):
        f.text(20, y - 8, title, "s-lbl")
        for off, size, used, label in blocks:
            x = 20 + off * sc
            f.raw(f'<rect x="{x:g}" y="{y}" width="{16 * sc - 2:g}" height="34" rx="3" fill="var(--amber)" fill-opacity="0.55"/>')
            w = min(size * sc, 860 - (x - 20) - 16 * sc)
            f.labeled(x + 16 * sc, y, w - 2, 34, label, role="asm" if used else None, title_cls="s-sm" if used else "s-mono",
                      faint=not used, dashed=not used)
        f.text(880 - 92, y - 8, end_label, "s-mono")

    row(34, "malloc(10)、malloc(100)、malloc(32) → +16、+48、+176",
        [(0, 16, 1, "10"), (32, 112, 1, "100（湊成 112）"), (160, 32, 1, "32"), (208, 3872, 0, "3872")], "4 塊")
    row(114, "free(+48)、malloc(50) → 又是 +48：第一個夠大的空塊，切開",
        [(0, 16, 1, "10"), (32, 64, 1, "50（64）"), (112, 32, 0, "32"), (160, 32, 1, "32"), (208, 3872, 0, "3872")], "5 塊")
    row(194, "free(+176)：前面空 32、後面空 3872，三塊併成一塊",
        [(0, 16, 1, "10"), (32, 64, 1, "50（64）"), (112, 3968, 0, "3968")], "3 塊")
    row(274, "全部 free：又是一整塊",
        [(0, 4080, 0, "4080")], "1 塊")
    row(354, "malloc(3000) → +16：併回來了才放得下",
        [(0, 3008, 1, "3000（湊成 3008），右邊還剩 1056")], "2 塊")
    f.raw('<rect x="20" y="400" width="14" height="10" rx="2" fill="var(--amber)" fill-opacity="0.55"/>')
    f.text(40, 409, "16 bytes 標頭：magic、size、prev、next（右邊超出一頁寬度的部分沒有照比例畫）", "s-sm")
    return figure(f, "切開讓小的要求不浪費，合併讓大的要求還放得下。少了合併，最後一列的 3000 bytes 就要再跟 kernel 要頁。")


# ---------------------------------------------------------------- 中間不是我們的
def f_gap():
    f = Fig("f-gap", 300, "程式自己呼叫 sbrk(5) 之後，malloc 要來的下一段空間和上一塊不相連，中間夾著 5 bytes 程式自己的資料與 11 bytes 對齊。"
            "上面：如果假設下一塊緊接在後面，標頭會寫在那 5 bytes 上，把程式的資料蓋掉。"
            "下面：標頭記 next，直接跳過去；合併之前檢查兩塊是否真的相鄰")
    f.text(20, 26, "假設「下一塊 = 這一塊的結尾」", "s-head")
    f.labeled(20, 38, 300, 46, "malloc 的最後一塊", role="asm")
    f.labeled(322, 38, 110, 46, "標頭蓋上來", sub="g g g g g 不見了", role="bios", sub_cls="s-mono")
    f.labeled(520, 38, 360, 46, "新要來的頁", role="asm")
    f.text(20, 142, "標頭記 next", "s-head")
    f.labeled(20, 154, 300, 46, "malloc 的最後一塊", sub="next ──", role="asm", sub_cls="s-mono")
    f.labeled(322, 154, 110, 46, "g g g g g", sub="程式的 5 bytes", role="dev", title_cls="s-mono")
    f.labeled(434, 154, 84, 46, "11 bytes", sub="對齊", faint=True, dashed=True)
    f.labeled(520, 154, 360, 46, "新要來的頁", sub="── prev", role="asm", sub_cls="s-mono")
    f.path("M170,202 C170,244 700,244 700,204")
    f.text(376, 254, "next 直接跳過去", "s-sm")
    f.text(20, 284, "free 要合併時先問：上一塊的結尾 == 下一塊的開頭？不相等就不併。", "s-sm")
    return figure(f, "break 不是 malloc 一個人的。中間那一段不屬於它，連標頭都不能寫。")


# ---------------------------------------------------------------- 要就全部，不然都不要
def f_rollback():
    f = Fig("f-rollback", 262, "只剩 5 個使用者的頁框時 sbrk 10 頁：前 5 頁配好、清 0、映射；第 6 頁拿不到頁框；"
            "把前 5 頁的映射拿掉、頁框還回去，break 維持原本的位置，回傳 -12")
    for i in range(10):
        ok = i < 5
        f.labeled(20 + i * 86, 40, 78, 44, f"第 {i + 1} 頁", role="asm" if ok else ("bios" if i == 5 else None),
                  title_cls="s-sm", faint=i > 5, dashed=i >= 5)
    f.text(20, 26, "① 一頁一頁配：配頁框 → 映射 → 清 0", "s-head")
    f.line(20, 102, 440, 102)
    f.text(456, 106, "✗ 第 6 頁：沒有頁框", "s-key")
    f.text(20, 150, "② 倒著還：拿掉 PTE、invlpg、還頁框", "s-head")
    for i in range(5):
        f.labeled(20 + i * 86, 164, 78, 44, "還回去", title_cls="s-sm", faint=True, dashed=True)
    f.line(440, 222, 24, 222)
    f.labeled(520, 164, 354, 44, "回傳 -12，break 沒動，5 個頁框都還在", role="c", title_cls="s-sm")
    f.text(20, 250, "只還頁框、不拿掉 PTE 也不行：那 5 頁還看得到，頁框卻可能已經配給別人。", "s-sm")
    return figure(f, "失敗的 system call 要像沒發生過：呼叫者看到 -12 之後，它的位址空間和呼叫之前一模一樣。")


# ---------------------------------------------------------------- 頁框分兩區
def f_zones():
    f = Fig("f-zones", 400, "實體記憶體分兩區：0 到 1 MB 不配；1 到 4 MB 有 768 個頁框，在一對一映射裡，page directory 與 page table 只能用這些；"
            "4 MB 以上約 31700 個。上面：使用者的頁也從最低處配起，一個程式要 3.5 MB（896 頁）就把 768 個用光，之後 spawn 回 -12。"
            "下面：使用者的頁從 4 MB 配起，低處留給 page table，spawn 成功")

    def bar(y, title, low, high):
        f.text(20, y - 10, title, "s-head")
        f.labeled(20, y, 90, 54, "0–1 MB", sub="不配", faint=True, dashed=True)
        f.box(110, y, 330, 54, "c")
        f.box(440, y, 440, 54, "dev", faint=True)
        for x, w, t, role in low + high:
            f.labeled(x, y + 8, w, 38, t, role=role, title_cls="s-sm")

    f.text(110, 24, "1–4 MB：768 個，kernel 用實體位址摸得到", "s-sm")
    f.text(440, 24, "4–128 MB：三萬多個，只能經過虛擬位址", "s-sm")
    bar(66, "都從最低處配", [(114, 322, "HEAP.ELF 的 heap：七百多頁，占滿", "bios")], [(444, 60, "其餘", "bios")])
    f.text(110, 146, "spawn 要一個 page directory、一張 page table → 低處一個都不剩 → -12", "s-key")
    bar(206, "Step 24：分開配", [(114, 90, "pd、pt …", "c")], [(444, 160, "heap：896 頁", "asm"), (610, 120, "其他程式", "dev")])
    f.text(110, 286, "spawn(\"COUNTER.ELF\") = 23", "s-key")
    f.text(20, 326, "哪些頁框一定要在 4 MB 以下？", "s-lbl")
    f.labeled(20, 340, 420, 44, "page directory、page table", sub="kernel 拿實體位址當指標改它們（Step 10）", role="c")
    f.labeled(460, 340, 420, 44, "程式的 text、data、heap、堆疊", sub="kernel 經過虛擬位址寫：哪裡都可以", role="dev")
    return figure(f, "低處的頁框少而且無可取代，所以留給非它不可的人。連 4 MB 以上都用完時，低處仍留 32 個不給使用者。")


FIGS = {"f-journey": f_journey, "f-dispatch": f_dispatch, "f-twocr3": f_twocr3, "f-stack": f_stack, "f-crt0": f_crt0,
        "f-layers": f_layers, "f-space": f_space, "f-blocks": f_blocks, "f-gap": f_gap, "f-rollback": f_rollback,
        "f-zones": f_zones}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        for k in sys.argv[1:]:
            print(FIGS[k]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
