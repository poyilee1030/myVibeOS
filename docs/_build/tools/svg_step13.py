#!/usr/bin/env python3
"""寫作用：產生 Step 13 章裡的機制圖，寫進 docs/_build/src/step13.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step13.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step13.py f-cpu      # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step13.body.html"

ROLE = {"kernel": "asm", "C": "c", "D": "dev", "A": "c", "B": "dev"}


# ---------------------------------------------------------------- 一顆 CPU 輪流跑
def f_cpu():
    f = Fig("f-cpu", 300, "上面一列：沒有多工時，CPU 從頭到尾只跑 kernel_main 一條執行流。下面一列：有多工時，"
            "PIT 每 10 ms 發一次 IRQ0，每 5 個 tick（50 ms）時間片用完就換下一個 task：kernel、C、D、kernel、C、D，"
            "30 個 tick 裡每個 task 各跑兩段。每一段結束都是一次 context switch")
    x0, tick = 150, 23.0
    f.text(20, 24, "時間 →（一格 = 1 個 PIT tick = 10 ms）", "s-sm")
    # 沒有多工
    f.text(20, 66, "沒有多工", "s-lbl")
    f.box(x0, 48, tick * 30, 30, role="asm", rx=3)
    f.ctext(x0 + tick * 15, 68, "kernel_main 一直跑（等 tick、等鍵盤時就空轉或 hlt）", "s-sm")
    # tick 刻度
    for i in range(31):
        x = x0 + i * tick
        h = 10 if i % 5 == 0 else 5
        f.raw(f'<line x1="{x:g}" y1="{118 - h:g}" x2="{x:g}" y2="118" stroke="var(--muted)" stroke-width="1"/>')
    f.raw(f'<line x1="{x0}" y1="118" x2="{x0 + tick * 30:g}" y2="118" stroke="var(--muted)" stroke-width="1"/>')
    for i in range(0, 31, 5):
        f.ctext(x0 + i * tick, 134, str(i), "s-mono")
    f.text(20, 122, "IRQ0", "s-key")
    # 有多工
    f.text(20, 176, "有多工", "s-lbl")
    seq = ["kernel", "C", "D", "kernel", "C", "D"]
    for k, name in enumerate(seq):
        x = x0 + k * 5 * tick
        f.box(x + 1, 156, 5 * tick - 2, 34, role=ROLE[name], rx=3)
        f.ctext(x + 2.5 * tick, 178, name, "s-lbl")
        if k:
            f.raw(f'<line x1="{x:g}" y1="146" x2="{x:g}" y2="200" stroke="var(--amber)" stroke-width="2"/>')
    f.text(x0 + 5 * tick - 30, 216, "▲ context switch：時間片（5 tick）用完，換下一個", "s-sm")
    f.text(20, 252, "C、D 是無窮迴圈、從不讓出；它們能輪流跑，全靠 IRQ0 把 CPU 搶回來（搶佔）。", "s-sm")
    f.text(20, 274, "實測（「搶佔」一節的實驗）：這 30 個 tick 裡 C 被換進來 2 次、D 2 次。", "s-sm")
    return figure(f, "一顆 CPU 同一時間只跑一條執行流。多工是「快速輪流」：每段很短，人眼看起來像同時在跑。")


# ---------------------------------------------------------------- PCB 與環
def f_pcb():
    f = Fig("f-pcb", 360, "左邊是 struct task 的 8 個欄位與位移：esp 在 0、pid 4、state 8、name 12 到 23、entry 24、stack 28、"
            "runs 32、next 36，共 40 bytes。esp 指向這個 task 自己的 kernel 堆疊裡、上次被換下來時的位置；stack 指向 heap 裡 4 KB 的堆疊底；"
            "next 指向環上的下一個 PCB。右邊是自我測試時的環：kernel（pid 0）→ A（pid 1）→ B（pid 2）→ 回到 kernel，current 指向正在跑的那一個")
    x, y0, w, rh = 30, 50, 250, 30
    f.text(x, 30, "struct task（40 bytes）", "s-head")
    fields = [("+0", "esp", "換下來時的堆疊指標"), ("+4", "pid", "編號"), ("+8", "state", "三種狀態之一"),
              ("+12", "name[12]", "\"A\"、\"kernel\"…"), ("+24", "entry", "進入函式"), ("+28", "stack", "堆疊底（kmalloc）"),
              ("+32", "runs", "被換進來幾次"), ("+36", "next", "環上的下一個")]
    for i, (off, name, desc) in enumerate(fields):
        y = y0 + i * rh
        f.box(x + 40, y, w - 40, rh, role="c" if i in (0, 7) else None, rx=0)
        f.text(x, y + 20, off, "s-mono")
        f.text(x + 50, y + 20, name, "s-key" if i in (0, 7) else "s-mono")
        f.text(x + 128, y + 20, desc, "s-sm")
    # esp → 堆疊
    f.labeled(330, 60, 150, 60, "自己的堆疊", "esp 指著上次停下的地方", role="asm", sub_cls="s-sm")
    f.path(f"M{x + w},{y0 + 15} H305 V90 H326")
    f.labeled(330, 150, 150, 50, "heap 裡 4 KB", "kmalloc(4096)", role="bios")
    f.path(f"M{x + w},{y0 + 5 * rh + 15} H315 V175 H326")
    # 環
    cx = [560, 700, 840]
    names = [("kernel", "pid 0"), ("A", "pid 1"), ("B", "pid 2")]
    for (n, p), xx in zip(names, cx):
        f.labeled(xx - 55, 130, 110, 54, n, p, role=ROLE[n])
    f.line(cx[0] + 55, 157, cx[1] - 59, 157)
    f.line(cx[1] + 55, 157, cx[2] - 59, 157)
    f.path(f"M{cx[2]},{184} V240 H{cx[0]} V188")
    f.ctext(700, 258, "next 串成一個環：沿著環走就是 round-robin", "s-sm")
    f.text(505, 100, "current", "s-key")
    f.line(540, 106, cx[0] - 20, 126)
    f.ctext(700, 300, "新 task 插在 kernel 的前一個（環的尾巴），", "s-sm")
    f.ctext(700, 318, "所以建立的順序 = 輪到的順序。", "s-sm")
    f.path(f"M{x + w},{y0 + 7 * rh + 15} H290 V330 H{cx[1]} V188", dashed=True)
    return figure(f, "PCB 只是一個 struct。最重要的欄位是 <code>esp</code>：一個 task 被暫停時的一切都在它的堆疊上，記住堆疊在哪就記住了全部。")


# ---------------------------------------------------------------- task_switch 四步
def f_switch():
    f = Fig("f-switch", 400, "task_switch 的四步。左邊是舊 task（prev）的堆疊，右邊是新 task（next）的堆疊。"
            "第一步：在 prev 的堆疊上推 ebp、ebx、esi、edi；第二步：把 esp 存進 prev->esp；第三步：把 next->esp 載進 esp，"
            "從此在 next 的堆疊上；第四步：pop edi、esi、ebx、ebp，ret 跳到 next 上次呼叫 task_switch 的下一行")
    def stack(x, title, items, esp_at, hl_from=None):
        f.text(x, 30, title, "s-head")
        for i, (t, role) in enumerate(items):
            y = 44 + i * 34
            f.box(x, y, 200, 34, role=role, rx=0, faint=(hl_from is not None and i < hl_from))
            f.ctext(x + 100, y + 22, t, "s-mono")
        ya = 44 + esp_at * 34 + 17
        f.text(x + 210, ya + 4, "← esp", "s-key")
    stack(40, "prev 的堆疊（換下來的一方）",
          [("new_esp", None), ("old_esp = &prev->esp", None), ("返回位址（呼叫者）", "c"),
           ("ebp", "asm"), ("ebx", "asm"), ("esi", "asm"), ("edi", "asm")], 6)
    stack(520, "next 的堆疊（上次換下來時留下的）",
          [("…（next 自己的東西）", None), ("返回位址", "c"), ("ebp", "asm"), ("ebx", "asm"), ("esi", "asm"),
           ("edi", "asm")], 5)
    steps = [("①", "push ebp、ebx、esi、edi（callee-saved）", 300),
             ("②", "movl %esp, (%eax)：存進 prev->esp", 326),
             ("③", "movl %ecx, %esp：換成 next->esp", 352),
             ("④", "pop edi、esi、ebx、ebp；ret", 378)]
    for n, t, y in steps:
        f.text(40, y, n, "s-key")
        f.text(64, y, t, "s-lbl")
    f.path("M330,250 C400,250 440,230 516,218")
    f.ctext(430, 268, "③ 換堆疊", "s-key")
    f.text(540, 300, "ret 從 next 的堆疊彈出返回位址：", "s-sm")
    f.text(540, 320, "回到 next 當初呼叫 task_switch 的下一行", "s-sm")
    f.text(540, 340, "（新 task 則是 task_trampoline）", "s-sm")
    f.text(540, 372, "eax、ecx、edx 不用存：cdecl 規定呼叫者自己負責", "s-sm")
    return figure(f, "context switch 的核心只有一行：<code>movl %ecx, %esp</code>。前面七條把舊 task 的狀態留在它自己的堆疊上（讀參數、四個 push、存 esp），後面五行從新 task 的堆疊上拿回它的狀態。")


# ---------------------------------------------------------------- 新 task 的假堆疊
def f_fake():
    f = Fig("f-fake", 380, "左邊：task_create 在新 task 的 4 KB 堆疊頂端假造的五格，由高往低是 task_trampoline 的位址、"
            "ebp 0、ebx 0、esi 0、edi 0，t->esp 指著 edi 那一格，看起來就像剛被 task_switch 換下來。右上：第一次被換進來時，"
            "pop 四個 0，ret 跳到 task_trampoline，它 sti、呼叫 entry、回來就 task_exit。右下：實驗把 trampoline 的位址放到最下面，"
            "它被 pop 進 edi，ret 拿到的是 0，跳到位址 0，CPU triple fault、重新開機")
    x = 40
    f.text(x, 28, "stack + 4096（堆疊頂，往下長）", "s-sm")
    items = [("task_trampoline", "c", "ret 拿這格"), ("0", "asm", "→ ebp"), ("0", "asm", "→ ebx"),
             ("0", "asm", "→ esi"), ("0", "asm", "→ edi")]
    for i, (t, role, note) in enumerate(items):
        y = 40 + i * 36
        f.box(x, y, 190, 36, role=role, rx=0)
        f.ctext(x + 95, y + 23, t, "s-mono")
        f.text(x + 200, y + 23, note, "s-sm")
    f.text(x + 200, 40 + 4 * 36 + 40, "← t->esp", "s-key")
    f.text(x, 40 + 5 * 36 + 22, "下面還有 4076 bytes 空著：", "s-sm")
    f.text(x, 40 + 5 * 36 + 40, "之後函式呼叫、中斷框架都疊在這裡", "s-sm")
    # 正常流程
    bx = 400
    f.text(bx, 28, "第一次被換進來", "s-head")
    flow = [("task_switch：pop ×4、ret", "asm"), ("task_trampoline：sti", "c"), ("current->entry()", "c"),
            ("回來了 → task_exit()", "c")]
    for i, (t, role) in enumerate(flow):
        y = 40 + i * 46
        f.labeled(bx, y, 230, 34, t, role=role)
        if i:
            f.line(bx + 115, y - 12, bx + 115, y - 2)
    f.text(bx + 240, 40 + 46 + 22, "IF=0 進來，自己開", "s-sm")
    # 實驗
    f.text(bx, 250, "實驗：trampoline 放到最下面", "s-head")
    f.labeled(bx, 262, 150, 34, "edi = trampoline", role="bios")
    f.labeled(bx + 170, 262, 150, 34, "ret 拿到 0", role="bios")
    f.labeled(bx + 340, 262, 120, 34, "jmp 0x0", role="bios")
    f.line(bx + 150, 279, bx + 166, 279)
    f.line(bx + 320, 279, bx + 336, 279)
    f.text(bx, 330, "位址 0 是 real mode 的中斷向量表，不是程式碼：", "s-sm")
    f.text(bx, 350, "CPU 越跑越亂，最後 triple fault、重新開機（本節的實驗）", "s-sm")
    return figure(f, "新 task 從來沒有被換下來過，所以要先替它「偽造」一份被換下來的現場。偽造的順序必須和 <code>task_switch</code> 的 pop 順序一模一樣。")


# ---------------------------------------------------------------- 合作式讓出的順序
def f_yield():
    f = Fig("f-yield", 330, "合作式測試的時間順序。三條橫線是 kernel、A、B，粗的一段是正在跑。kernel 呼叫 task_yield 換給 A；"
            "A 記下 A、task_yield 換給 B；B 記下 B、task_yield 換回 kernel；kernel 發現 A、B 還活著，再讓出……三輪之後 order 是 ABABAB，"
            "A、B 的函式回來，經 task_exit 變成 zombie")
    lanes = [("kernel", 70), ("A", 150), ("B", 230)]
    x0 = 120
    for n, y in lanes:
        f.text(30, y + 5, n, "s-lbl")
        f.raw(f'<line x1="{x0}" y1="{y}" x2="880" y2="{y}" stroke="var(--muted)" stroke-width="1" stroke-dasharray="2 4"/>')
    seg = 70
    order = ["kernel", "A", "B"] * 3 + ["kernel", "A", "B", "kernel"]
    ys = dict(lanes)
    log = ""
    for k, n in enumerate(order):
        x = x0 + k * seg
        if x + seg > 900:
            break
        f.box(x + 2, ys[n] - 12, seg - 6, 24, role=ROLE[n], rx=3)
        if n in "AB" and k < 9:
            log += n
            f.ctext(x + seg / 2, ys[n] + 4, f"記 {n}", "s-sm")
        elif n in "AB":
            f.ctext(x + seg / 2, ys[n] + 4, "exit", "s-sm")
        else:
            f.ctext(x + seg / 2, ys[n] + 4, "yield", "s-sm")
        if k + 1 < len(order) and x + 2 * seg <= 900:
            nx = x + seg
            f.line(nx - 2, ys[n], nx + 2, ys[order[k + 1]] + (-14 if ys[order[k + 1]] > ys[n] else 14))
    f.text(x0, 285, "order[]：A B A B A B（kernel 自己不記）", "s-key")
    f.text(x0, 310, "每一個箭頭都是一次 task_yield → schedule → task_switch；沿著環 kernel → A → B → kernel 走。", "s-sm")
    return figure(f, "合作式（cooperative）多工：只有 task 自己呼叫 <code>task_yield</code> 才換人。順序完全照環走，所以記錄是確定的 ABABAB。")


# ---------------------------------------------------------------- 搶佔時 C 的堆疊
def f_irqpath():
    f = Fig("f-irqpath", 430, "IRQ0 打斷 task C 時，C 的堆疊由高往低疊了：CPU 推的 eflags、cs、eip；stub 推的 error code 與向量；"
            "pusha 的 8 個暫存器；ds、es、fs、gs；給 irq_handler 的參數 regs*；irq_handler、schedule 的呼叫框架；"
            "最後 task_switch 推的 ebp、ebx、esi、edi，C 的 esp 存進 PCB。換到 D 之後，等下一次輪到 C，"
            "從這裡 pop、ret 回 schedule、irq_handler、irq_common，iret 回到 task_c 的迴圈裡")
    x = 40
    f.text(x, 24, "task C 的堆疊（被 IRQ0 打斷、換走時）", "s-head")
    rows = [("eflags  cs  eip", "dev", "CPU 進中斷時推（IF 在 eflags 裡）"),
            ("err_code  int_no", "asm", "irq0 stub 推"),
            ("eax … edi（pusha）", "asm", "irq_common"),
            ("ds  es  fs  gs", "asm", "irq_common"),
            ("regs*、返回位址", "c", "call irq_handler"),
            ("irq_handler 的區域變數", "c", "已經送了 EOI"),
            ("返回位址", "c", "call schedule"),
            ("schedule 的區域變數（flags）", "c", ""),
            ("返回位址", "c", "call task_switch"),
            ("ebp  ebx  esi  edi", "bios", "task_switch 推")]
    for i, (t, role, note) in enumerate(rows):
        y = 36 + i * 34
        f.box(x, y, 260, 34, role=role, rx=0)
        f.ctext(x + 130, y + 22, t, "s-mono")
        if note:
            f.text(x + 270, y + 22, note, "s-sm")
    f.text(x + 270, 36 + 9 * 34 + 44, "← C->esp（存進 PCB）", "s-key")
    f.text(x, 410, "高位址在上；整份「現場」都在 C 自己的堆疊上，PCB 只記最後的 esp。", "s-sm")
    # 右邊：返回路徑
    bx = 560
    f.text(bx, 24, "下一次輪到 C", "s-head")
    path = [("task_switch：pop、ret", "bios"), ("回到 schedule：irq_restore", "c"), ("回到 irq_handler", "c"),
            ("回到 irq_common：pop、iret", "asm"), ("task_c 的 count_c++", "dev")]
    for i, (t, role) in enumerate(path):
        y = 50 + i * 62
        f.labeled(bx, y, 300, 38, t, role=role)
        if i:
            f.line(bx + 150, y - 22, bx + 150, y - 2)
    f.text(bx, 380, "C 完全不知道自己被暫停過：", "s-sm")
    f.text(bx, 398, "iret 還原的 eflags 讓 IF 回到 1", "s-sm")
    return figure(f, "搶佔式的 context switch 發生在中斷 handler 的最深處。被換走的 task 停在「中斷處理到一半」的狀態，回來時把剩下的路走完。")


# ---------------------------------------------------------------- EOI 的順序
def f_eoi():
    f = Fig("f-eoi", 330, "上：先送 EOI 再換 task。主 PIC 的 ISR bit 0 在送 EOI 時清掉，換到 C 之後，下一個 tick 照樣進來，"
            "時間片用完再換。下：先換 task、EOI 留到回來時才送。換到 C 之後 ISR bit 0 一直是 1，下一個 IRQ0 只能在 IRR 裡排隊，"
            "C 永遠不會被搶走，因為輪到 kernel 才會走回 irq_handler 送 EOI。實驗讀到 pic0 irr=01 isr=01、EIP 在 task_c")
    x0, W = 160, 700
    def lane(y, title, eoi_first):
        f.text(20, y + 6, title, "s-lbl")
        f.text(20, y + 46, "主 PIC ISR bit 0", "s-sm")
        f.box(x0, y - 12, 120, 26, role="asm", rx=3)
        f.ctext(x0 + 60, y + 5, "kernel", "s-sm")
        f.raw(f'<line x1="{x0 + 120}" y1="{y - 22}" x2="{x0 + 120}" y2="{y + 60}" stroke="var(--c-dev)" stroke-width="2"/>')
        f.text(x0 + 124, y - 26, "IRQ0", "s-key")
        if eoi_first:
            f.box(x0 + 124, y - 12, 60, 26, role="bios", rx=3)
            f.ctext(x0 + 154, y + 5, "EOI", "s-sm")
            for k, n in enumerate(["C", "D", "kernel"]):
                xx = x0 + 190 + k * 170
                f.box(xx, y - 12, 160, 26, role=ROLE[n], rx=3)
                f.ctext(xx + 80, y + 5, n, "s-sm")
            # ISR: high 120..184 then low
            f.raw(f'<path d="M{x0},{y + 50} H{x0 + 120} V{y + 32} H{x0 + 184} V{y + 50} H{x0 + W}" fill="none" '
                  f'stroke="var(--amber)" stroke-width="2"/>')
            f.text(x0 + 300, y + 46, "每個 tick 都進得來，時間片用完照常換", "s-sm")
        else:
            f.box(x0 + 124, y - 12, W - 124, 26, role="c", rx=3)
            f.ctext(x0 + 124 + (W - 124) / 2, y + 5, "C（無窮迴圈）……", "s-sm")
            f.raw(f'<path d="M{x0},{y + 50} H{x0 + 120} V{y + 32} H{x0 + W}" fill="none" stroke="var(--amber)" '
                  f'stroke-width="2"/>')
            f.text(x0 + 240, y + 46, "一直是 1：之後的 IRQ0 只能在 IRR 排隊", "s-sm")
    lane(60, "EOI → schedule", True)
    lane(200, "schedule → EOI", False)
    f.text(20, 314, "實驗：pic0: irr=01 imr=fc isr=01，EIP 停在 task_c，EFL 的 IF 位 = 1（中斷是開的，卡住的是 PIC）", "s-sm")
    return figure(f, "PIC 在收到 EOI 之前，不會再送同一條（以及更低優先權的）IRQ。換 task 之前不送 EOI，等於把計時器關掉了。")


# ---------------------------------------------------------------- task 的狀態
def f_states():
    f = Fig("f-states", 300, "task 的狀態圖。task_create 之後是 READY；schedule 選中它變成 RUNNING；時間片用完或 task_yield，"
            "它回到 READY；進入函式回來或 task_exit、被 task_kill，變成 ZOMBIE；之後別的 task 呼叫 schedule 時，reap 把它從環上拿掉、"
            "kfree 堆疊與 PCB")
    f.labeled(40, 110, 130, 50, "task_create", "kmalloc PCB＋堆疊", role=None, dashed=True)
    f.labeled(250, 110, 140, 50, "READY", "在環上等", role="c", title_cls="s-key")
    f.labeled(500, 110, 140, 50, "RUNNING", "current", role="asm", title_cls="s-key")
    f.labeled(720, 110, 140, 50, "ZOMBIE", "還站在自己的堆疊上", role="bios", title_cls="s-key")
    f.line(170, 135, 246, 135)
    f.path("M390,122 C430,90 460,90 496,122")
    f.ctext(445, 82, "schedule 選中", "s-sm")
    f.path("M500,150 C460,182 430,182 394,150")
    f.ctext(445, 200, "時間片用完／task_yield", "s-sm")
    f.line(640, 135, 716, 135)
    f.ctext(678, 100, "task_exit", "s-sm")
    f.path("M320,160 V230 H790 V164", dashed=True)
    f.ctext(560, 248, "task_kill（不在跑的 task 直接標記）", "s-sm")
    f.labeled(720, 30, 140, 40, "回收（freed）", role=None, dashed=True)
    f.line(790, 110, 790, 74)
    f.text(800, 96, "reap", "s-key")
    f.ctext(450, 286, "reap 只在別的 task 的 schedule 裡做：zombie 自己不能釋放自己正在用的堆疊", "s-sm")
    return figure(f, "三個狀態加上「建立」與「回收」兩個動作。ZOMBIE 這一站存在的唯一理由，是一個 task 不能在自己的堆疊上 <code>kfree</code> 自己的堆疊。")


# ---------------------------------------------------------------- heap 的競爭
def f_race():
    f = Fig("f-race", 330, "上：沒有關中斷的 kmalloc。task A 在 heap_alloc 裡找到空塊 b，還沒標成用掉就被 IRQ0 換走；"
            "task B 也呼叫 kmalloc，找到同一塊 b、標成用掉、拿走；換回 A，A 接著把 b 標成用掉、也拿走：兩個 task 拿到同一塊記憶體。"
            "下：kmalloc 先 irq_save 關中斷，整個 heap_alloc 做完才 irq_restore，IRQ0 只能等到那之後才進來")
    x0 = 150
    f.text(20, 50, "沒有鎖", "s-lbl")
    f.box(x0, 32, 200, 30, role="c", rx=3)
    f.ctext(x0 + 100, 52, "A：找到空塊 b", "s-sm")
    f.raw(f'<line x1="{x0 + 204}" y1="22" x2="{x0 + 204}" y2="100" stroke="var(--c-dev)" stroke-width="2"/>')
    f.text(x0 + 208, 20, "IRQ0：換 task", "s-key")
    f.box(x0 + 210, 70, 260, 30, role="dev", rx=3)
    f.ctext(x0 + 340, 90, "B：kmalloc → 也找到 b、拿走", "s-sm")
    f.box(x0 + 476, 32, 220, 30, role="c", rx=3)
    f.ctext(x0 + 586, 52, "A：把 b 標成用掉、拿走", "s-sm")
    f.text(x0, 130, "→ A 和 B 拿到同一個位址，互相蓋掉對方的資料；heap 的標頭也可能被切壞", "s-sm")
    f.text(20, 210, "irq_save", "s-lbl")
    f.box(x0, 192, 300, 30, role="c", rx=3)
    f.text(x0 + 12, 212, "A：cli → heap_alloc → popf", "s-sm")
    f.raw(f'<line x1="{x0 + 262}" y1="182" x2="{x0 + 262}" y2="232" stroke="var(--c-dev)" stroke-width="2" '
          f'stroke-dasharray="3 3"/>')
    f.text(x0 + 266, 180, "IRQ0 來了：在 PIC 排隊", "s-key")
    f.box(x0 + 306, 230, 260, 30, role="dev", rx=3)
    f.ctext(x0 + 436, 250, "IF=1 後才進來；B 看到完整的 heap", "s-sm")
    f.text(20, 300, "單一 CPU 上，「這段期間不准被中斷」就足以讓一段程式碼不可分割。多顆 CPU 時另一顆不管 IF，要用 spinlock。", "s-sm")
    return figure(f, "多工帶來的第一個新問題：兩個 task 共用的資料。單一 CPU 上最簡單的鎖就是關中斷。")


FIGS = {"f-cpu": f_cpu, "f-pcb": f_pcb, "f-switch": f_switch, "f-fake": f_fake, "f-yield": f_yield,
        "f-irqpath": f_irqpath, "f-eoi": f_eoi, "f-states": f_states, "f-race": f_race}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
