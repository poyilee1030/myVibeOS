#!/usr/bin/env python3
"""寫作用：產生 Step 17 章裡的機制圖，寫進 docs/_build/src/step17.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step17.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step17.py f-elf      # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step17.body.html"


# ---------------------------------------------------------------- ELF 檔 → 記憶體
def f_elf():
    f = Fig("f-elf", 390, "COUNTER.ELF 的檔案佈局：位移 0 是 52 bytes 的 ELF 標頭，位移 52 起是兩個 32 bytes 的 program header；"
            "位移 0x1000 起是 text 段（.text 與 .rodata，0x153 bytes），位移 0x2000 起是 data 段（.data 4 bytes）；"
            "最後是符號表與 section header，loader 不看。text 段放到虛擬位址 0x40000000、唯讀可執行；"
            "data 段放到 0x40001000、可寫，記憶體裡佔 0x820 bytes，多出來的是 .bss，清成 0")
    f.text(20, 26, "檔案（COUNTER.ELF，8700 bytes）", "s-head")
    parts = [("0", "ELF 標頭", "52 bytes", "asm", 100), ("52", "program header × 2", "64 bytes", "bios", 160),
             ("", "空著", "", None, 90), ("0x1000", "text 段", ".text .rodata", "c", 160),
             ("0x2000", "data 段", ".data（4 bytes）", "dev", 150), ("0x2004", "符號表、section header", "loader 不看", None, 200)]
    x = 20
    pos = {}
    for off, name, sub, role, w in parts:
        f.labeled(x, 40, w - 6, 54, name, sub=sub or None, role=role, faint=role is None, dashed=role is None,
                  title_cls="s-sm" if w < 120 else "s-lbl")
        if off:
            f.text(x, 112, off, "s-mono")
        pos[name] = x + (w - 6) / 2
        x += w
    mem = [("0x40000000", "text：r-x，1 頁", "c", 300), ("0x40001000", "data：rw-，.data 4 bytes + .bss 0x800", "dev", 380),
           ("…", "沒有映射", None, 80), ("0x403FF000", "堆疊", "bios", 100)]
    x = 20
    mpos = {}
    for addr, name, role, w in mem:
        f.box(x, 190, w - 6, 48, role=role, rx=4, faint=role is None, dashed=role is None)
        f.ctext(x + (w - 6) / 2, 219, name, "s-sm")
        f.text(x, 258, addr, "s-mono")
        mpos[addr] = x + (w - 6) / 2
        x += w
    f.line(pos["text 段"] + 40, 98, mpos["0x40000000"], 186)
    f.line(pos["data 段"], 98, mpos["0x40001000"], 186)
    f.text(20, 290, "↑ 記憶體（這個行程自己的位址空間）", "s-head")
    f.text(20, 296 + 20, "program header 告訴 loader：檔案的哪一段（offset、filesz）放到哪個虛擬位址（vaddr、memsz）、什麼權限（flags）。", "s-sm")
    f.text(20, 340, "堆疊不在 ELF 裡：loader 自己替它配使用者區的最後一頁，esp 從 0x40400000 往下長。", "s-sm")
    f.text(20, 364, "位移與大小取自 readelf（替身工具鏈）；圖不照比例。", "s-sm")
    return figure(f, "ELF 是「檔案裡的資料」與「記憶體裡的位置」之間的對照表。loader 只看 program header，不看 section。")


# ---------------------------------------------------------------- program header 的欄位
def f_phdr():
    f = Fig("f-phdr", 260, "COUNTER.ELF 第二個 program header 的八個欄位：type 1（PT_LOAD）、offset 0x2000、vaddr 0x40001000、"
            "paddr 0x40001000、filesz 4、memsz 0x820、flags 6（RW）、align 0x1000。loader 用到 type、offset、vaddr、filesz、memsz、flags")
    fields = [("type", "1", "PT_LOAD", "bios"), ("offset", "0x2000", "檔案位移", "c"), ("vaddr", "0x40001000", "虛擬位址", "c"),
              ("paddr", "…", "不用", None), ("filesz", "4", "檔案裡", "dev"), ("memsz", "0x820", "記憶體裡", "dev"),
              ("flags", "6", "R W", "bios"), ("align", "0x1000", "不用", None)]
    f.text(20, 26, "Elf32_Phdr：8 個 4 bytes 的欄位（data 段）", "s-head")
    w = 860 / 8
    for i, (name, val, sub, role) in enumerate(fields):
        x = 20 + i * w
        f.box(x, 40, w - 6, 52, role=role, rx=4, faint=role is None)
        f.ctext(x + (w - 6) / 2, 71, val, "s-mono")
        f.ctext(x + (w - 6) / 2, 114, name, "s-mono")
        f.ctext(x + (w - 6) / 2, 134, sub, "s-sm")
    f.text(20, 176, "檢查（全部在配頁之前）：type 不是 1 或 memsz 是 0 的跳過；filesz ≤ memsz；", "s-sm")
    f.text(20, 200, "vaddr 到 vaddr + memsz 整段在 0x40000000 與堆疊頁之間（加法不能溢位）；offset + filesz 在檔案裡。", "s-sm")
    f.text(20, 224, "flags：PF_X 1、PF_W 2、PF_R 4。有 W 的段映射成可寫，其餘唯讀；進入點要落在有 X 的段裡。", "s-sm")
    return figure(f, "一個 program header = 一個要放進記憶體的段。每一個欄位都是檔案說的，loader 都要先驗過才相信。")


# ---------------------------------------------------------------- filesz 與 memsz
def f_bss():
    f = Fig("f-bss", 260, "data 段：檔案裡只有 4 bytes（value 的初值 -1），記憶體裡佔 0x820 bytes。0x40001000 是 value，"
            "0x40001004 到 0x4000101F 是對齊的空隙，0x40001020 起 2048 bytes 是 zeros（.bss），loader 先把整頁清 0，"
            "再把那 4 bytes 讀進來，.bss 自然就是 0")
    f.text(20, 26, "檔案：data 段（offset 0x2000，filesz 4）", "s-head")
    f.box(20, 40, 110, 40, role="dev", rx=3)
    f.ctext(75, 65, "ff ff ff ff", "s-sm")
    f.text(144, 65, "value 的初值 -1", "s-sm")
    f.text(110, 116, "↓ 記憶體：0x40001000 那一頁（memsz 0x820）", "s-head")
    f.box(20, 136, 110, 44, role="dev", rx=3)
    f.ctext(75, 162, "value", "s-sm")
    f.box(134, 136, 60, 44, role=None, rx=3, faint=True, dashed=True)
    f.ctext(164, 162, "空隙", "s-sm")
    f.box(198, 136, 420, 44, role="c", rx=3)
    f.ctext(408, 162, "zeros[512]：.bss，2048 bytes，全是 0", "s-sm")
    f.box(622, 136, 258, 44, role=None, rx=3, faint=True, dashed=True)
    f.ctext(751, 162, "這一頁剩下的部分（也是 0）", "s-sm")
    f.line(75, 84, 75, 132)
    for x, a in ((20, "1000"), (198, "1020"), (622, "1820")):
        f.text(x, 198, "0x4000" + a, "s-mono")
    f.text(20, 232, "順序很重要：先清整頁、再讀 filesz 那麼多。反過來會把剛讀進來的資料清掉。", "s-sm")
    return figure(f, ".bss 是「一開始要是 0 的全域變數」。存 0 不需要佔檔案空間，所以 ELF 只記一個比 filesz 大的 memsz。")


# ---------------------------------------------------------------- 兩份 page directory
def f_pd():
    f = Fig("f-pd", 360, "兩個 COUNTER 行程各有一份 page directory。第 0 格（前 4 MB 的一對一映射）、0xE0000000 的 heap 等 kernel 的 PDE "
            "兩份都指向同一張 page table；第 256 格（0x40000000 起）各指向自己的 page table，"
            "所以虛擬位址 0x40001000 在行程 A 是一個頁框、在行程 B 是另一個頁框")
    for col, (name, pdname) in enumerate((("行程 A（pid 8）", "page directory A"), ("行程 B（pid 9）", "page directory B"))):
        x = 20 + col * 600
        f.text(x, 26, name, "s-head")
        f.labeled(x, 40, 260, 36, pdname, role="asm")
        rows = [("第 0 格：前 4 MB", "c"), ("第 896 格：heap", "c"), ("第 256 格：0x40000000", "dev")]
        for i, (t, role) in enumerate(rows):
            f.labeled(x, 90 + i * 50, 260, 38, t, role=role, title_cls="s-sm")
    f.labeled(330, 90, 240, 38, "共用：一對一的 page table", role="c", title_cls="s-sm")
    f.labeled(330, 140, 240, 38, "共用：heap 的 page table", role="c", title_cls="s-sm")
    f.line(280, 109, 326, 109)
    f.line(620, 109, 574, 109)
    f.line(280, 159, 326, 159)
    f.line(620, 159, 574, 159)
    f.labeled(20, 250, 260, 38, "A 的 page table → 頁框 X", role="dev", title_cls="s-sm")
    f.labeled(620, 250, 260, 38, "B 的 page table → 頁框 Y", role="dev", title_cls="s-sm")
    f.path("M150,230 L150,246")
    f.path("M750,230 L750,246")
    f.text(20, 318, "同一個虛擬位址 0x40001000（value）：A 查到頁框 X、B 查到頁框 Y。A 寫 8、B 寫 9，互不影響。", "s-sm")
    f.text(20, 342, "kernel 的部分兩邊一模一樣：換 CR3 之後，kernel 的程式、堆疊、heap 都還在原來的位址。", "s-sm")
    return figure(f, "每個行程一份 page directory，但只有使用者區是私有的；kernel 那幾格共用同一批 page table。")


# ---------------------------------------------------------------- 換 CR3
def f_cr3():
    f = Fig("f-cr3", 300, "schedule 換 task 時一起換 CR3：kernel（pid 0）用 kernel 的 page directory；換到 COUNTER A 寫 A 的；"
            "換到 B 寫 B 的；回到 kernel 再寫回 kernel 的。CR3 一樣的時候不寫，因為寫 CR3 會清掉整個 TLB")
    steps = [("kernel（pid 0）", "CR3 = kernel 的", "asm"), ("COUNTER A（pid 8）", "CR3 = A 的", "dev"),
             ("COUNTER B（pid 9）", "CR3 = B 的", "c"), ("kernel（pid 0）", "CR3 = kernel 的", "asm"),
             ("COUNTER A", "CR3 = A 的", "dev")]
    for i, (t, sub, role) in enumerate(steps):
        x = 20 + i * 174
        f.labeled(x, 40, 160, 60, t, sub=sub, role=role)
        if i:
            f.line(x - 14, 70, x - 2, 70)
    f.text(20, 136, "每一個箭頭都是 schedule：", "s-sm")
    f.text(40, 162, "tss_set_kernel_stack(next->kstack_top);   // Step 14", "s-mono")
    f.text(40, 186, "paging_switch(next->cr3);                 // Step 17：0 = kernel 那一份", "s-mono")
    f.text(40, 210, "task_switch(&prev->esp, next->esp);", "s-mono")
    f.text(20, 248, "換 CR3 時 CPU 正在 kernel 裡跑：kernel 的頁每一份都一樣，所以下一條指令照樣取得到。", "s-sm")
    f.text(20, 272, "實驗：拿掉 paging_switch → 程式在 kernel 的位址空間裡跑，0x40000000 沒有映射，第一條指令就 #PF。", "s-sm")
    return figure(f, "位址空間跟著 task 走：CR3 是 PCB 的一部分，context switch 時和堆疊一起換。")


# ---------------------------------------------------------------- 兩趟載入
def f_load():
    f = Fig("f-load", 330, "elf_load 的兩趟：第一趟在目前的位址空間（kernel 的）讀標頭、檢查、在新的 page directory 裡配頁映射，"
            "不寫任何使用者的頁；第二趟關中斷、CR3 換成新的，把新配的頁清 0、用 fat_read 把每一段直接讀進它的虛擬位址，"
            "再把 CR3 換回來、開中斷")
    f.box(20, 30, 410, 230, role="asm", rx=8, faint=True)
    f.text(34, 54, "第一趟：CR3 = kernel 的", "s-head")
    a = [("讀 52 bytes 標頭、檢查", "bios"), ("讀 program header、檢查每一段", "bios"),
         ("pd_map：配頁、映射到新的 pd", "c"), ("配堆疊頁 0x403FF000", "c")]
    for i, (t, role) in enumerate(a):
        f.labeled(36, 70 + i * 46, 378, 34, t, role=role, title_cls="s-sm")
    f.box(460, 30, 420, 230, role="dev", rx=8, faint=True)
    f.text(474, 54, "第二趟：關中斷、CR3 = 新的", "s-head")
    b = [("paging_switch(pd)", "asm"), ("新配的頁全部清 0", "c"), ("fat_read(f, offset, vaddr, filesz)", "c"),
         ("paging_switch(current->cr3)", "asm")]
    for i, (t, role) in enumerate(b):
        f.labeled(476, 70 + i * 46, 388, 34, t, role=role, title_cls="s-mono" if role == "asm" or i == 2 else "s-sm")
    f.line(430, 145, 456, 145)
    f.text(20, 290, "為什麼要切 CR3：0x40000000 在 kernel 的位址空間裡什麼都沒有（或是別人的）；直接寫，寫錯地方。", "s-sm")
    f.text(20, 314, "為什麼要關中斷：中途被換走，schedule 會把 CR3 換成目前這個 task 的，回來時就不是新的那一份了。", "s-sm")
    return figure(f, "先在不碰使用者記憶體的情況下決定好一切，再短暫切進新的位址空間把資料放好。")


# ---------------------------------------------------------------- 檢查
def f_checks():
    f = Fig("f-checks", 340, "elf_load 依序檢查：magic、32 位元小端序、i386 執行檔、program header 表、每一段的 filesz ≤ memsz、"
            "段在使用者區、段的資料在檔案裡、進入點在可執行段。BAD.ELF 在第一關（magic）被擋，EVIL.ELF 在第六關（段在 0x00100000）被擋；"
            "實驗拿掉第六關，EVIL.ELF 在最後一關（進入點）被擋；就算全拿掉，pd_map 也只准映射使用者區")
    checks = [("magic 7f 45 4c 46", "BAD.ELF 停在這裡"), ("32 位元、小端序", ""), ("i386 執行檔（type 2、machine 3）", ""),
              ("program header 表在檔案裡", ""), ("filesz ≤ memsz", ""), ("段整個在使用者區", "EVIL.ELF 停在這裡"),
              ("段的資料在檔案裡", ""), ("進入點在可執行的段", "拿掉上一關：EVIL.ELF 停在這裡")]
    for i, (t, note) in enumerate(checks):
        y = 20 + i * 36
        role = "bios" if note else "c"
        f.box(20, y, 420, 30, role=role, rx=3, faint=not note)
        f.text(34, y + 20, f"{i + 1}. {t}", "s-sm")
        if note:
            f.text(460, y + 20, note, "s-key")
    f.text(20, 318, "第 9 道（最後一道）是 pd_map 自己：只准映射 0x40000000–0x7FFFFFFF，其他 page table 是大家共用的 kernel 的。", "s-sm")
    return figure(f, "ELF 是使用者給的資料。每一個欄位都檢查過、在配任何一頁之前，才開始載入；檢查一層擋不住，下一層還在。")


# ---------------------------------------------------------------- 行程的一生
def f_life():
    f = Fig("f-life", 330, "process_spawn：fat_open 找檔案、pd_create 建 page directory、elf_load 載入、task_spawn_in 建 joinable 的 task；"
            "task 被排到時 enter_user 用 iret 進 ring 3，從進入點開始跑；exit 之後變成 zombie。"
            "process_wait：task_wait 收結束碼、讓出一次讓 reap 回收 PCB 與 kernel 堆疊、pd_destroy 還掉使用者區的頁、page table 與 page directory")
    row1 = [("fat_open", "找檔案"), ("pd_create", "抄 kernel 的 PDE"), ("elf_load", "配頁、放資料"), ("task_spawn_in", "cr3、進入點")]
    f.text(20, 26, "process_spawn", "s-head")
    for i, (t, sub) in enumerate(row1):
        x = 20 + i * 220
        f.labeled(x, 40, 200, 52, t, sub=sub, role="c", title_cls="s-mono")
        if i:
            f.line(x - 18, 66, x - 2, 66)
    f.text(20, 136, "ring 3", "s-head")
    f.labeled(240, 120, 420, 48, "enter_user → 進入點 0x40000000 → main → exit(code)", role="dev", title_cls="s-sm")
    f.path("M780,96 L780,144 L664,144")
    f.text(20, 214, "process_wait", "s-head")
    row2 = [("task_wait", "收結束碼"), ("task_yield", "reap：PCB、堆疊"), ("pd_destroy", "頁、頁表、目錄")]
    for i, (t, sub) in enumerate(row2):
        x = 240 + i * 220
        f.labeled(x, 228, 200, 52, t, sub=sub, role="bios", title_cls="s-mono")
        if i:
            f.line(x - 18, 254, x - 2, 254)
    f.path("M240,170 L240,200 L340,200 L340,224")
    f.text(20, 314, "驗收：兩份 COUNTER 跑完之後，空頁框數和跑之前一樣；shell 的 mem 也還是 32468。", "s-sm")
    return figure(f, "建立位址空間 → 載入 → 進 ring 3 → exit → 收回。每一個配出去的頁框，在最後一格都要還回來。")


# ---------------------------------------------------------------- 共用位址空間的實驗
def f_shared():
    f = Fig("f-shared", 290, "實驗：兩份 COUNTER 共用一份 page directory。A 把 value 寫成 8，讓出；B 把同一格寫成 9，讓出；"
            "A 回來讀 value 是 9，回傳 9；B 也回傳 9。位址空間分開時，A 回傳 8、B 回傳 9")
    f.text(20, 26, "共用一份（實驗）", "s-head")
    f.text(470, 26, "各自一份（正常）", "s-head")
    seq_bad = [("A：value = 8", "dev"), ("B：value = 9", "c"), ("A：return value → 9", "bios"), ("B：return value → 9", "c")]
    seq_ok = [("A：value = 8（頁框 X）", "dev"), ("B：value = 9（頁框 Y）", "c"), ("A：return value → 8", "dev"), ("B：return value → 9", "c")]
    for i, (t, role) in enumerate(seq_bad):
        f.labeled(20, 40 + i * 48, 400, 36, t, role=role, title_cls="s-sm")
    for i, (t, role) in enumerate(seq_ok):
        f.labeled(470, 40 + i * 48, 410, 36, t, role=role, title_cls="s-sm")
    f.text(20, 252, "左邊兩份都回傳 9：B 寫的那一格，就是 A 的 value。這正是 Step 15 只能一次跑一個程式的原因。", "s-sm")
    return figure(f, "同一個虛擬位址，要對到不同的頁框，兩個程式才不會互相踩到。")


FIGS = {"f-elf": f_elf, "f-phdr": f_phdr, "f-bss": f_bss, "f-pd": f_pd, "f-cr3": f_cr3, "f-load": f_load,
        "f-checks": f_checks, "f-life": f_life, "f-shared": f_shared}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
