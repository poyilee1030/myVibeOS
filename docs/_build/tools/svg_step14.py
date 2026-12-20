#!/usr/bin/env python3
"""寫作用：產生 Step 14 章裡的機制圖，寫進 docs/_build/src/step14.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step14.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step14.py f-rings    # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step14.body.html"


# ---------------------------------------------------------------- 特權等級
def f_rings():
    f = Fig("f-rings", 330, "x86 的四個特權等級畫成同心的方框：最裡面 ring 0 是 kernel，ring 1、2 沒有用，最外面 ring 3 是使用者程式。"
            "右邊的表：ring 0 可以執行 cli、hlt、in/out、lgdt，可以讀寫所有頁；ring 3 執行這些指令會 #GP，只能碰 PG_USER 的頁，"
            "進 kernel 只能經過 IDT 裡 DPL=3 的門（Step 15）或被中斷、出例外")
    cx, cy = 190, 165
    for i, (w, h, role, name) in enumerate([(340, 290, "dev", "ring 3：使用者程式"), (260, 216, None, "ring 2（不用）"),
                                            (190, 150, None, "ring 1（不用）"), (110, 70, "asm", "ring 0：kernel")]):
        f.box(cx - w / 2, cy - h / 2, w, h, role=role, rx=14, faint=(role is None))
        f.ctext(cx, cy - h / 2 + 18 if i < 3 else cy + 5, name, "s-sm" if i in (1, 2) else "s-lbl")
    x = 400
    rows = [("", "ring 0（CPL 0）", "ring 3（CPL 3）"),
            ("cli、sti、hlt", "可以", "#GP"),
            ("in、out（IOPL=0）", "可以", "#GP"),
            ("lgdt、lidt、mov cr3", "可以", "#GP"),
            ("沒有 PG_USER 的頁", "可以讀寫", "#PF"),
            ("有 PG_USER 的頁", "可以讀寫", "可以讀寫"),
            ("進 kernel", "—", "中斷、例外、int 0x80")]
    for i, (a, b, c) in enumerate(rows):
        y = 40 + i * 38
        cls = "s-head" if i == 0 else "s-lbl"
        f.text(x, y + 20, a, "s-mono" if i else cls)
        f.text(x + 190, y + 20, b, cls if i == 0 else "s-sm")
        f.text(x + 330, y + 20, c, cls if i == 0 else ("s-key" if c.startswith("#") else "s-sm"))
        if i:
            f.raw(f'<line x1="{x}" y1="{y + 2}" x2="890" y2="{y + 2}" stroke="var(--muted)" stroke-opacity="0.4" stroke-width="1"/>')
    f.text(x, 318, "CPL = 目前在跑的程式碼的等級，就是 CS 的低 2 位", "s-sm")
    return figure(f, "保護是 CPU 做的，不是 kernel 每一行去檢查：程式在 ring 3 執行特權指令、碰 kernel 的頁，CPU 當場丟例外，控制權回到 kernel。")


# ---------------------------------------------------------------- selector 與 GDT
def f_selector():
    f = Fig("f-selector", 360, "上：selector 的 16 個 bit：高 13 位是 GDT 的索引、bit 2 是 TI（0 = GDT）、低 2 位是 RPL。"
            "0x1B = 索引 3、RPL 3；0x23 = 索引 4、RPL 3；0x28 = 索引 5、RPL 0。下：新的 GDT 六格：null、kernel code（access 0x9A）、"
            "kernel data（0x92）、user code（0xFA）、user data（0xF2）、TSS（0x89，base 是 tss 結構的位址、limit 103）")
    x0, cw = 40, 40
    f.text(x0, 24, "selector（16 bits）", "s-head")
    for i in range(16):
        x = x0 + i * cw
        role = "c" if i < 13 else ("bios" if i == 13 else "asm")
        f.box(x, 34, cw, 30, role=role, rx=0)
        f.ctext(x + cw / 2, 54, str(15 - i), "s-mono")
    f.ctext(x0 + 13 * cw / 2, 82, "index：GDT 的第幾格", "s-sm")
    f.ctext(x0 + 13 * cw + cw / 2, 82, "TI", "s-sm")
    f.ctext(x0 + 14 * cw + cw, 82, "RPL", "s-sm")
    ex = [("0x1B", "0000000000011", "0", "11", "index 3、RPL 3：user code"),
          ("0x23", "0000000000100", "0", "11", "index 4、RPL 3：user data"),
          ("0x28", "0000000000101", "0", "00", "index 5、RPL 0：TSS")]
    for k, (v, idx, ti, rpl, note) in enumerate(ex):
        y = 104 + k * 24
        f.text(x0, y + 4, v, "s-key")
        f.text(x0 + 60, y + 4, f"{idx} {ti} {rpl}", "s-mono")
        f.text(x0 + 250, y + 4, note, "s-sm")
    f.text(x0, 196, "新的 GDT（kernel/gdt.c）", "s-head")
    gdt = [("0", "0x00", "null", None, "—"), ("1", "0x08", "kernel code", "asm", "0x9A"), ("2", "0x10", "kernel data", "asm", "0x92"),
           ("3", "0x18", "user code", "dev", "0xFA"), ("4", "0x20", "user data", "dev", "0xF2"), ("5", "0x28", "TSS", "bios", "0x89")]
    for i, (n, off, name, role, acc) in enumerate(gdt):
        x = x0 + i * 140
        f.labeled(x, 208, 130, 52, name, f"+{off}　access {acc}", role=role)
    f.text(x0, 290, "DPL 寫在描述符裡（access byte 的 bit 6–5）：誰有資格用這一格。", "s-sm")
    f.text(x0, 312, "RPL 寫在 selector 裡：「我以哪個等級來要這一格」。載入時 CPU 檢查 max(CPL, RPL) ≤ DPL（資料段）。", "s-sm")
    f.text(x0, 334, "載入 CS 時規則更嚴：iret 到 ring 3，CS 的 RPL 必須是 3（實驗：寫成 0x18 → #GP err=0x18）。", "s-sm")
    return figure(f, "selector 不是位址，是「GDT 第幾格 + 我的等級」。user 的兩個 selector 都把 RPL 設成 3，所以是 0x1B、0x23，不是 0x18、0x20。")


# ---------------------------------------------------------------- access byte
def f_access():
    f = Fig("f-access", 260, "四個 access byte 拆成 bit：P、DPL（兩位）、S、type（四位）。kernel code 0x9A = 1 00 1 1010；"
            "user code 0xFA = 1 11 1 1010；user data 0xF2 = 1 11 1 0010；TSS 0x89 = 1 00 0 1001。"
            "kernel 和 user 的 code 只差 DPL 那兩位")
    x0, cw = 200, 54
    heads = ["P", "DPL", "DPL", "S", "type", "type", "type", "type"]
    for i, h in enumerate(heads):
        f.ctext(x0 + i * cw + cw / 2, 30, h, "s-sm")
    f.ctext(x0 + 8 * cw + 60, 30, "意思", "s-sm")
    rows = [("0x9A kernel code", "10011010", "asm", "ring 0、可執行可讀"),
            ("0xFA user code", "11111010", "dev", "ring 3、可執行可讀"),
            ("0xF2 user data", "11110010", "dev", "ring 3、可讀寫"),
            ("0x89 TSS", "10001001", "bios", "系統描述符、32-bit TSS")]
    for r, (name, bits, role, mean) in enumerate(rows):
        y = 42 + r * 46
        f.text(20, y + 26, name, "s-mono")
        for i, b in enumerate(bits):
            hl = (i in (1, 2) and r in (0, 1, 2)) or (i == 3 and r == 3)
            f.box(x0 + i * cw, y, cw, 38, role=role if hl else None, rx=0)
            f.ctext(x0 + i * cw + cw / 2, y + 25, b, "s-key" if hl else "s-mono")
        f.text(x0 + 8 * cw + 14, y + 25, mean, "s-sm")
    f.text(20, 244, "S = 0 表示「系統描述符」：type 1001 不再是 code/data 的旗標，而是「可用的 32-bit TSS」。", "s-sm")
    return figure(f, "Step 3 寫過 0x9A、0x92；這一步只是把 DPL 那兩位從 00 改成 11，再加一個系統描述符。")


# ---------------------------------------------------------------- TSS 與 esp0
def f_tss():
    f = Fig("f-tss", 330, "左：32-bit TSS 的 104 bytes，只用到三個欄位：esp0（位移 4）、ss0（位移 8）、iomap_base（位移 102）。"
            "中：ring 3 的程式被 IRQ0 打斷，CPU 先讀 TSS 的 ss0:esp0，換到那個堆疊，再推框架。右：esp0 指向目前這個 task 的 kernel 堆疊頂；"
            "schedule 每次換 task 都改寫 esp0")
    x = 30
    f.text(x, 24, "struct tss（104 bytes）", "s-head")
    fields = [("+0", "prev", False), ("+4", "esp0", True), ("+8", "ss0 = 0x10", True), ("+12", "esp1 ss1 esp2 ss2", False),
              ("+28", "cr3 eip eflags …", False), ("+72", "es cs ss ds fs gs ldt", False), ("+102", "iomap_base = 104", True)]
    for i, (off, name, hl) in enumerate(fields):
        y = 36 + i * 36
        f.box(x + 44, y, 190, 36, role="bios" if hl else None, rx=0, faint=not hl)
        f.text(x, y + 23, off, "s-mono")
        f.ctext(x + 139, y + 23, name, "s-key" if hl else "s-mono")
    f.text(x, 310, "硬體 task switch 才用得到其他欄位；我們用軟體的 task_switch。", "s-sm")
    # 中間：流程
    bx = 330
    steps = [("ring 3：count++ 迴圈", "dev"), ("IRQ0 進來（CPL 3 → 0）", None), ("CPU 讀 TSS：ss0、esp0", "bios"),
             ("換堆疊，推 ss esp eflags cs eip", "asm"), ("irq0 stub → irq_common …", "asm")]
    for i, (t, role) in enumerate(steps):
        y = 36 + i * 54
        f.labeled(bx, y, 250, 36, t, role=role, dashed=(role is None))
        if i:
            f.line(bx + 125, y - 18, bx + 125, y - 2)
    # 右：esp0
    rx = 620
    f.text(rx, 24, "esp0 = 目前 task 的 kernel 堆疊頂", "s-head")
    f.labeled(rx + 20, 50, 240, 44, "task ring3（pid 5）", "kstack_top = stack + 4096", role="c")
    f.labeled(rx + 20, 130, 240, 44, "task 0（kernel）", "kstack_top = 0x90000", role="asm")
    f.text(rx + 20, 214, "schedule() 在 task_switch 之前：", "s-sm")
    f.text(rx + 20, 234, "tss_set_kernel_stack(", "s-mono")
    f.text(rx + 40, 252, "next->kstack_top)", "s-mono")
    f.text(rx + 20, 282, "沒更新的話，ring 3 的中斷框架", "s-sm")
    f.text(rx + 20, 302, "會推到別的 task 的堆疊上（實驗）", "s-sm")
    f.path(f"M{bx + 250},{36 + 2 * 54 + 18} C600,160 600,80 {rx + 16},72")
    return figure(f, "在 ring 3 時 CPU 手上沒有可以信任的 kernel 堆疊（使用者的 esp 可能是任何值），所以它從 TSS 拿一個。TSS 在這裡就是「放 esp0 的地方」。")


# ---------------------------------------------------------------- esp0 沒更新
def f_esp0bug():
    f = Fig("f-esp0bug", 300, "esp0 沒有更新時：TSS 的 esp0 一直是 0x90000，也就是 kernel_main（pid 0）的開機堆疊頂。"
            "ring 3 的 task 被 IRQ0 打斷時，CPU 把框架推到 0x90000 往下，蓋掉 kernel_main 正在用的區域變數與返回位址。"
            "之後輪到 kernel_main 返回時，跳到一個被蓋掉的位址（實驗：eip=0x8FF2D，在堆疊裡），kernel 例外停機")
    x = 40
    f.text(x, 24, "0x90000 往下：pid 0 的堆疊", "s-head")
    rows = [("kernel_main 的區域變數", "asm"), ("usermode_selftest 的返回位址", "asm"), ("…", None), ("task_switch 存的暫存器", "asm")]
    for i, (t, role) in enumerate(rows):
        y = 36 + i * 36
        f.box(x, y, 260, 36, role=role, rx=0, faint=(role is None))
        f.ctext(x + 130, y + 23, t, "s-mono")
    f.text(x + 270, 59, "← 0x90000", "s-key")
    # 疊上去的框架
    bx = 420
    f.text(bx, 24, "ring 3 被 IRQ0 打斷（esp0 還是 0x90000）", "s-head")
    frame = ["ss = 0x23", "useresp = 0x40002ffc", "eflags", "cs = 0x1b", "eip = 0x400000xx", "…pusha、ds…"]
    for i, t in enumerate(frame):
        y = 36 + i * 30
        f.box(bx, y, 260, 30, role="bios", rx=0)
        f.ctext(bx + 130, y + 20, t, "s-mono")
    f.path(f"M{bx},{70} C380,70 360,80 {x + 264},{80}")
    f.ctext(370, 112, "同一塊記憶體", "s-sm")
    f.text(x, 250, "結果：kernel_main 換回來、一路返回時，彈出的是被蓋掉的返回位址。", "s-sm")
    f.text(x, 272, "實驗：EXC 0x0D（#GP）eip=0x0008FF2D：CPU 在 0x90000 底下的堆疊裡「執行」資料。", "s-sm")
    return figure(f, "每個 task 有自己的 kernel 堆疊，esp0 就要跟著換。這個錯誤不會當場出事，要等到被蓋掉的那個 task 返回時才爆，是最難追的一種。")


# ---------------------------------------------------------------- iret 進 ring 3
def f_iret():
    f = Fig("f-iret", 300, "enter_user 在 kernel 堆疊上排出五格，由高往低：ss = 0x23、esp = 0x40003000、eflags（IF = 1）、cs = 0x1B、"
            "eip = 0x40000000。iret 彈出 eip、cs，發現 CS 的 RPL 3 比目前的 CPL 0 權限低，就再彈出 esp 與 ss，"
            "從此 CPU 在 ring 3、執行 0x40000000、堆疊在 0x40003000")
    x = 40
    f.text(x, 24, "iret 之前的 kernel 堆疊", "s-head")
    rows = [("ss = 0x23", "dev", "user data，RPL 3"), ("esp = 0x40003000", "dev", "使用者堆疊頁的頁尾"),
            ("eflags | 0x200", "asm", "IF = 1"), ("cs = 0x1B", "dev", "user code，RPL 3"), ("eip = 0x40000000", "c", "程式的第一個 byte")]
    for i, (t, role, note) in enumerate(rows):
        y = 36 + i * 40
        f.box(x, y, 220, 40, role=role, rx=0)
        f.ctext(x + 110, y + 25, t, "s-mono")
        f.text(x + 230, y + 25, note, "s-sm")
    f.text(x + 230, 36 + 4 * 40 + 54, "← esp（iret 從這裡開始彈）", "s-key")
    bx = 560
    f.text(bx, 24, "iret 做的事", "s-head")
    steps = [("彈出 eip、cs", "c"), ("CS.RPL(3) > CPL(0)：要降等級", "asm"), ("再彈出 eflags、esp、ss", "asm"),
             ("CPL = 3，從 0x40000000 執行", "dev")]
    for i, (t, role) in enumerate(steps):
        y = 36 + i * 58
        f.labeled(bx, y, 300, 38, t, role=role)
        if i:
            f.line(bx + 150, y - 20, bx + 150, y - 2)
    f.text(x, 286, "ds、es、fs、gs iret 不管：enter_user 先自己載入 0x23。", "s-sm")
    return figure(f, "x86 沒有「跳到 ring 3」的指令，只有「從中斷返回」。所以進 user mode 的方法是假裝自己正在從一個 ring 3 的中斷返回。")


# ---------------------------------------------------------------- 從 ring 0 與 ring 3 被中斷
def f_frames():
    f = Fig("f-frames", 300, "比較兩種中斷框架。左：在 ring 0 被中斷，CPU 不換堆疊，在原來的堆疊上推 eflags、cs、eip。"
            "右：在 ring 3 被中斷，CPU 先換到 TSS 的 esp0，再推 ss、useresp、eflags、cs、eip，比左邊多兩格。"
            "struct regs 最後兩個欄位 useresp、ss 只有右邊這種情況才有效")
    def col(x, title, rows, note):
        f.text(x, 24, title, "s-head")
        for i, (t, role) in enumerate(rows):
            y = 36 + i * 34
            f.box(x, y, 250, 34, role=role, rx=0)
            f.ctext(x + 125, y + 22, t, "s-mono")
        f.text(x, 36 + len(rows) * 34 + 24, note, "s-sm")
    col(40, "ring 0 被中斷（原來的堆疊）",
        [("eflags", "dev"), ("cs = 0x08", "dev"), ("eip", "dev"), ("err_code、int_no", "asm"), ("pusha、ds…gs", "asm")],
        "沒有換堆疊：esp 本來就是 kernel 的")
    col(480, "ring 3 被中斷（TSS 的 esp0）",
        [("ss = 0x23", "bios"), ("useresp", "bios"), ("eflags", "dev"), ("cs = 0x1b", "dev"), ("eip", "dev"),
         ("err_code、int_no", "asm"), ("pusha、ds…gs", "asm")],
        "多推的兩格 = struct regs 的 useresp、ss（⑤）")
    f.text(40, 290, "isr_common 不用分兩種寫法：多出來的兩格在框架的最上面，前面的欄位位置不變；iret 自己會看 CS 決定要不要多彈兩格。", "s-sm")
    return figure(f, "從 ring 3 進來時，CPU 在框架最上面多推了「使用者的堆疊在哪」。返回時 iret 看到 CS 是 ring 3，再把它們彈回去。")


# ---------------------------------------------------------------- 虛擬位址的配置
def f_vmap():
    f = Fig("f-vmap", 330, "這一步的虛擬位址配置，由低往高：0 到 4 MB 一對一映射，kernel、VGA、頁表都在這裡，沒有 PG_USER；"
            "0x40000000 一頁使用者程式、0x40002000 一頁使用者堆疊，兩頁都有 PG_USER，PDE 也有；0xC0000000 起是 Step 10 的測試區，"
            "0xD0000000 起需求分頁區，0xE0000000 起 heap，task 的 kernel 堆疊在 heap 裡，都沒有 PG_USER")
    x, w = 140, 300
    regions = [("0xE0000000", "heap（PCB、task 的 kernel 堆疊）", "asm", False),
               ("0xD0000000", "需求分頁區（Step 10）", "asm", False),
               ("0xC0000000", "Step 10 的測試映射", "asm", False),
               ("0x40002000", "使用者堆疊（1 頁）", "dev", True),
               ("0x40000000", "使用者程式（1 頁）", "dev", True),
               ("0x00000000", "一對一映射 4 MB：kernel、VGA、頁表", "asm", False)]
    for i, (addr, name, role, user) in enumerate(regions):
        y = 30 + i * 46
        f.box(x, y, w, 38, role=role, rx=3)
        f.ctext(x + w / 2, y + 24, name, "s-sm")
        f.text(20, y + 24, addr, "s-mono")
        f.text(x + w + 14, y + 24, "PG_USER" if user else "只有 ring 0", "s-key" if user else "s-sm")
    f.text(560, 60, "ring 3 能碰的只有兩頁：", "s-lbl")
    f.text(560, 84, "程式自己、它的堆疊。", "s-lbl")
    f.text(560, 130, "其他位址一碰就 #PF：", "s-sm")
    f.text(560, 150, "error code 的 U 位（bit 2）= 1", "s-sm")
    f.text(560, 196, "全部 task 共用這一份頁表：", "s-sm")
    f.text(560, 216, "同一時間只能有一個使用者程式", "s-sm")
    f.text(560, 236, "放在 0x40000000（Step 17 才分開）。", "s-sm")
    f.text(20, 316, "圖不照比例。", "s-sm")
    return figure(f, "user mode 的保護其實是分頁在做：同一份頁表，ring 0 看得到全部，ring 3 只看得到標了 PG_USER 的頁。")


# ---------------------------------------------------------------- 兩層 U/S
def f_us():
    f = Fig("f-us", 280, "CPU 查一個虛擬位址時，PDE 和 PTE 的 U/S 位都要是 1，ring 3 才能用。表列出四種組合：兩層都有才可以；"
            "PDE 沒有、PTE 有，ring 3 一樣 #PF（實驗：0x40000000 的第一次取指令就 #PF，error code 5）。"
            "#PF 的 error code 低 3 位：P、W、U，0x5 = 頁存在（權限不符）、讀、來自 user")
    x = 40
    f.text(x, 24, "ring 3 存取一個頁：兩層取比較嚴的", "s-head")
    heads = ["PDE U/S", "PTE U/S", "ring 3 可以用嗎"]
    for i, h in enumerate(heads):
        f.text(x + i * 130, 54, h, "s-sm")
    rows = [("1", "1", "可以", "dev"), ("1", "0", "#PF", "bios"), ("0", "1", "#PF（實驗）", "bios"), ("0", "0", "#PF", "bios")]
    for r, (a, b, c, role) in enumerate(rows):
        y = 64 + r * 36
        f.box(x, y, 110, 30, role="dev" if a == "1" else None, rx=3, faint=(a == "0"))
        f.ctext(x + 55, y + 20, a, "s-mono")
        f.box(x + 130, y, 110, 30, role="dev" if b == "1" else None, rx=3, faint=(b == "0"))
        f.ctext(x + 185, y + 20, b, "s-mono")
        f.text(x + 260, y + 20, c, "s-key" if c.startswith("#") else "s-lbl")
    bx = 520
    f.text(bx, 24, "#PF 的 error code（0x5）", "s-head")
    bits = [("bit 2 U", "1", "來自 ring 3"), ("bit 1 W", "0", "讀"), ("bit 0 P", "1", "頁存在，權限不符")]
    for i, (n, v, m) in enumerate(bits):
        y = 44 + i * 44
        f.text(bx, y + 22, n, "s-mono")
        f.box(bx + 80, y, 40, 34, role="bios" if v == "1" else None, rx=0)
        f.ctext(bx + 100, y + 22, v, "s-key")
        f.text(bx + 134, y + 22, m, "s-sm")
    f.text(bx, 200, "Step 10 的 #PF handler 已經會解讀：", "s-sm")
    f.text(bx, 220, "(protection, read, user)", "s-mono")
    f.text(x, 262, "map_page 在 flags 有 PG_USER 時，也把那一格 PDE 的 PG_USER 打開（打開就不收回）。", "s-sm")
    return figure(f, "頁的權限檢查兩層都看。Step 10 建 PDE 時只開了 present 和 write，這一步要替使用者的那一區補上 U/S。")


FIGS = {"f-rings": f_rings, "f-selector": f_selector, "f-access": f_access, "f-tss": f_tss, "f-esp0bug": f_esp0bug,
        "f-iret": f_iret, "f-frames": f_frames, "f-vmap": f_vmap, "f-us": f_us}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
