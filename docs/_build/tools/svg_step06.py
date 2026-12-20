#!/usr/bin/env python3
"""寫作用：產生 Step 6 章裡的機制圖，寫進 docs/_build/src/step06.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step06.py           # 全部重寫進原稿
      python3 docs/_build/tools/svg_step06.py f-gate    # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step06.body.html"


# ---------------------------------------------------------------- trap 與 fault 的 eip
def f_trapfault():
    f = Fig("f-trapfault", 250, "上：int3 在 0x7F93、只佔 1 byte，trap 推上堆疊的返回位址是下一條指令 0x7F94，返回之後繼續往下。"
            "下：div %ecx 在 0x7FCB，fault 推的是出事的那條指令 0x7FCB，返回會重新執行它；沒有東西可修，所以 handler 停機")
    f.text(20, 24, "trap：int $3（objdump 與 handler 印的 eip）", "s-head")
    f.labeled(20, 36, 150, 40, "0x7F93：cc", "int3", role="c", title_cls="s-key")
    f.labeled(176, 36, 180, 40, "0x7F94：下一條", "印出 back from ISR…", role="c", title_cls="s-key")
    f.raw('<path d="M265,76 V96" fill="none" stroke="var(--c-cpu)" stroke-width="2"/>')
    f.text(278, 98, "eip = 0x7F94：返回就從這裡繼續", "s-sm")
    f.text(20, 140, "fault：除以零", "s-head")
    f.labeled(20, 152, 180, 40, "0x7FCB：f7 f1", "div %ecx", role="c", title_cls="s-key")
    f.labeled(206, 152, 150, 40, "下一條", "沒有執行到", role=None, dashed=True)
    f.raw('<path d="M110,192 V212" fill="none" stroke="var(--c-cpu)" stroke-width="2"/>')
    f.text(124, 214, "eip = 0x7FCB：返回會再除一次零，所以停機", "s-sm")
    x = 560
    f.text(x, 24, "三種例外，差在返回位址", "s-head")
    rows = [("trap", "推下一條指令", "返回就繼續（#BP、#OF）"), ("fault", "推出事的指令", "修好原因再重來（#PF）"),
            ("abort", "位置不可靠", "只能停機（#DF、#MC）")]
    for i, (k, a, b) in enumerate(rows):
        y = 36 + i * 60
        f.labeled(x, y, 90, 46, k, role="cpu", title_cls="s-key")
        f.text(x + 104, y + 20, a, "s-lbl")
        f.text(x + 104, y + 38, b, "s-sm")
    return figure(f, "handler 印的 eip 不是一定指著出事的指令：trap 指下一條、fault 指它自己。這決定了 handler 能不能直接返回。")


# ---------------------------------------------------------------- 三種來源走同一張 IDT
def f_kinds():
    f = Fig("f-kinds", 260, "三種來源都經過同一張 IDT：例外是 CPU 執行指令時自己發現的，向量 0 到 31 由 Intel 規定；"
            "軟體中斷是 int n 指令，向量任選；硬體中斷由計時器、鍵盤經過 PIC 送來，myVibeOS 用 32 到 47。"
            "cli 清掉的 IF 只擋硬體中斷，例外與 int n 照樣進來")
    srcs = [("例外", "CPU 執行指令時發現：除以零、無效指令…", "0–31（Intel 規定）", "cpu", "這一章"),
            ("軟體中斷", "int n 指令（int $3、之後的 int $0x80）", "任選", "c", "這一章的 int $3"),
            ("硬體中斷 IRQ", "計時器、鍵盤經過 PIC", "32–47（PIC 設定）", "dev", "Step 7")]
    for i, (t, s, v, r, w) in enumerate(srcs):
        y = 24 + i * 72
        f.labeled(20, y, 330, 56, t, s, role=r)
        f.text(362, y + 26, v, "s-key")
        f.text(362, y + 44, w, "s-sm")
        f.path(f"M520,{y + 28} H600 V130 H640")
    f.raw('<rect x="530" y="187" width="44" height="18" rx="3" fill="var(--panel)" stroke="var(--c-dev)" stroke-dasharray="4 3"/>')
    f.text(552, 200, "IF", "s-key", anchor="middle")
    f.labeled(642, 98, 238, 64, "IDT（256 格）", "IDTR 指到它；每格一個處理程式", role="cpu")
    f.text(20, 248, "cli 只擋最下面那條路（IF 閘門）；例外和 int n 不看 IF，這一章從頭到尾 IF = 0，照樣進了 handler。", "s-sm")
    return figure(f, "三種事件共用一張表。差別在誰引起、能不能被 <code>cli</code> 擋住，以及處理完要不要通知 PIC（Step 7 的 EOI）。")


# ---------------------------------------------------------------- gate descriptor
def f_gate():
    f = Fig("f-gate", 330, "IDTR 是位址 0x8FE0、上限 0x7FF，指到 256 格、每格 8 bytes 的 IDT。第 0 格的 8 bytes 是 2c 89 08 00 00 8e 00 00："
            "前兩個 byte 是處理程式位址的低 16 位 0x892C，接著是選擇子 0x0008，一個 0，型態 0x8E，最後兩個 byte 是位址的高 16 位 0。"
            "0x8E 展開是 P 等於 1、DPL 等於 00、bit 4 等於 0、type 1110 也就是 32-bit interrupt gate，進入時自動清 IF")
    f.text(20, 24, "IDTR = 0x8FE0、上限 0x7FF（256 × 8 − 1）", "s-head")
    f.labeled(20, 36, 200, 40, "IDT[0]  0x8FE0", "→ isr0 = 0x892C", role="cpu", title_cls="s-key")
    f.labeled(226, 36, 200, 40, "IDT[3]  0x8FF8", "→ isr3 = 0x8947", role="cpu", title_cls="s-key")
    f.labeled(432, 36, 200, 40, "IDT[32…255]", ".bss 清零：P = 0", role=None, dashed=True, title_cls="s-key")
    f.text(20, 112, "第 0 格的 8 bytes（monitor 讀到的）", "s-head")
    fields = [("2c 89", "位址低 16 位", "0x892C", 2), ("08 00", "選擇子", "0x0008", 2), ("00", "保留", "0", 1),
              ("8e", "型態", "見下", 1), ("00 00", "位址高 16 位", "0x0000", 2)]
    x = 20
    for b, n, v, w in fields:
        ww = w * 80
        hl = b == "8e"
        f.box(x, 124, ww - 4, 36, role="cpu" if hl else "c", rx=3)
        f.ctext(x + (ww - 4) / 2, 147, b, "s-key")
        f.ctext(x + (ww - 4) / 2, 178, n, "s-sm")
        f.ctext(x + (ww - 4) / 2, 196, v, "s-mono")
        x += ww
    f.text(x + 10, 147, "＝「跳到 0x08:0x0000892C」", "s-sm")
    # 0x8E bits
    f.text(20, 236, "型態 byte 0x8E = 1000 1110", "s-head")
    bits = [("1", "P", "這格有效"), ("00", "DPL", "只有 ring 0 能 int n"), ("0", "0", "系統描述符"),
            ("1110", "type", "32-bit interrupt gate：進門清 IF")]
    x = 20
    for v, n, d in bits:
        w = 40 + len(v) * 26
        f.labeled(x, 248, w, 36, v, n, role="cpu", title_cls="s-key")
        f.text(x + w / 2, 304, d, "s-sm", anchor="middle")
        x += w + 70
    f.text(20, 324, "trap gate 是 type 1111，差別只在進門時不清 IF。P = 0 的格子被觸發會變成 #NP / #GP，查得到原因，不會跳到位址 0。", "s-sm")
    return figure(f, "IDT 的一格和 GDT 的一格一樣把位址拆開放（為了和 80286 相容）。中間那個 <code>8e</code> 決定了它是 interrupt gate、只給 ring 0 用、而且有效。")


# ---------------------------------------------------------------- 兩種堆疊變成同一個形狀
def f_shapes():
    f = Fig("f-shapes", 300, "左：沒有 error code 的例外，例如 0 號，CPU 推 EFLAGS、CS、EIP；ISR_NOERR 的 stub 再推一個 0 和向量編號。"
            "右：有 error code 的例外，例如 8 號，CPU 多推一個 error code；ISR_ERR 的 stub 只推向量編號。"
            "兩邊從此長一樣：EFLAGS、CS、EIP、error code、向量編號，再跳到同一個 isr_common")
    def col(x, title, rows):
        f.text(x, 24, title, "s-head")
        for i, (t, who) in enumerate(rows):
            y = 36 + i * 36
            role = {"CPU": "cpu", "stub": "asm"}[who]
            f.labeled(x, y, 190, 30, t, role=role, title_cls="s-key")
            f.text(x + 200, y + 20, who + " 推", "s-sm")
    col(20, "0 號 #DE：ISR_NOERR", [("EFLAGS", "CPU"), ("CS", "CPU"), ("EIP", "CPU"), ("0（假的 error code）", "stub"),
                                   ("0（向量編號）", "stub")])
    col(470, "8 號 #DF：ISR_ERR", [("EFLAGS", "CPU"), ("CS", "CPU"), ("EIP", "CPU"), ("error code", "CPU"),
                                  ("8（向量編號）", "stub")])
    f.path("M115,216 V246 H440 V262")
    f.path("M565,216 V246 H460", arrow=False)
    f.labeled(300, 264, 300, 32, "jmp isr_common：同一個形狀", role="asm")
    f.text(640, 284, "高位址在上，往下 push", "s-sm")
    return figure(f, "Intel 規定 8、10–14、17 號會多推一個 error code。沒有的 stub 自己補一個 0，<code>isr_common</code> 和 C 就只要認一種框架。")


# ---------------------------------------------------------------- isr_common
def f_common():
    f = Fig("f-common", 352, "isr_common 的順序：pusha 存 8 個通用暫存器、push ds es fs gs、段暫存器換成 0x10、cld、"
            "把 ESP 當成 struct regs 指標 push 上去、call isr_handler、丟掉參數；回來後逆序 pop gs fs es ds、popa、"
            "丟掉向量編號與 error code 兩個 dword、iret 彈回 EIP、CS、EFLAGS")
    down = [("pusha", "第 90 行：eax…edi 8 個"), ("push ds, es, fs, gs", "第 91–94 行"), ("段暫存器 = 0x10", "第 96–100 行"),
            ("cld", "第 107 行：C 假設 DF = 0"), ("push %esp（= regs*）", "第 109–110 行：cdecl 的參數"),
            ("call isr_handler", "第 111 行 → C")]
    up = [("addl $4, %esp", "第 112 行：丟掉參數"), ("pop gs, fs, es, ds", "第 114–117 行：逆序"), ("popa", "第 118 行"),
          ("addl $8, %esp", "第 119 行：丟掉 int_no、err_code"), ("iret", "第 120 行：EIP、CS、EFLAGS")]
    f.text(20, 24, "存起來、呼叫 C", "s-head")
    for i, (a, b) in enumerate(down):
        y = 36 + i * 46
        f.labeled(20, y, 220, 38, a, role="c" if "call" in a else "asm", title_cls="s-key")
        f.text(250, y + 24, b, "s-sm")
        if i < len(down) - 1:
            f.line(130, y + 38, 130, y + 44)
    f.text(480, 24, "回來、還原、返回", "s-head")
    for i, (a, b) in enumerate(up):
        y = 36 + i * 46
        f.labeled(480, y, 200, 38, a, role="asm", title_cls="s-key")
        f.text(690, y + 24, b, "s-sm")
        if i < len(up) - 1:
            f.line(580, y + 38, 580, y + 44)
    f.path("M130,304 V320 H440 V55 H478")
    f.text(450, 314, "C 回來", "s-sm")
    f.text(20, 344, "左邊每一個 push，右邊都有一個對應的 pop，順序相反；最後的 iret 一次彈三個值，這是 C 的 ret 做不到的。", "s-sm")
    return figure(f, "<code>isr_common</code> 是一個「存、叫、還」的三明治。C 函式只看到一個 <code>struct regs *</code>，堆疊的事全部由這 30 行組語處理。")


# ---------------------------------------------------------------- error code 標錯
def f_errcode():
    f = Fig("f-errcode", 340, "把 0 號標成有 error code 之後：stub 不再補 0，但 CPU 對除以零其實不推 error code，框架少了一格。"
            "C 照原本的位移讀，每個欄位都往上錯一格：err 讀到 EIP 0x7FCB，eip 讀到 CS 0x8，cs 讀到 EFLAGS 0x46，eflags 讀到框架之外的值")
    actual = ["EFLAGS 0x46", "CS 0x08", "EIP 0x7FCB", "0（向量編號）", "pusha、段暫存器…"]
    fields = ["eflags", "cs", "eip", "err_code", "int_no"]
    reads = ["框架外：0x8C68", "0x46", "0x8", "0x7FCB", "0"]
    f.text(20, 24, "堆疊上實際有的（沒有補 0）", "s-head")
    f.text(420, 24, "C 以為的欄位", "s-head")
    f.text(640, 24, "handler 印出", "s-head")
    f.box(20, 36, 260, 34, dashed=True, faint=True, rx=3)
    f.ctext(150, 58, "（框架之外）", "s-sm")
    for i, a in enumerate(actual):
        y = 76 + i * 40
        f.labeled(20, y, 260, 34, a, role="cpu" if i < 3 else "asm", title_cls="s-key")
    for i, (fld, rd) in enumerate(zip(fields, reads)):
        y = 36 + i * 40
        f.labeled(420, y, 180, 34, fld, role="c", title_cls="s-key")
        f.text(640, y + 22, rd, "s-key" if i < 4 else "s-sm")
        f.line(282, y + 17, 416, y + 17)
    f.text(20, 306, "每一行都錯一格，但每個數字看起來都合理：CPU 沒有出錯，錯的是 C 讀框架的位置。", "s-sm")
    f.text(20, 328, "實跑：EXC 0x00000000: Divide Error (#DE)  err=0x00007FCB  eip=0x00000008", "s-mono")
    return figure(f, "<code>struct regs</code> 是用位移去讀堆疊的。push 少一個，C 讀到的每一個欄位就整排偏一格，而且不會報錯。")


# ---------------------------------------------------------------- iret 與 ret
def f_iret():
    f = Fig("f-iret", 300, "左：iret 從堆疊彈出 EIP、CS、EFLAGS 三個 dword，ESP 回到被打斷之前的位置，EFLAGS 裡的 IF 也被還原。"
            "右：ret 只彈 EIP 0x7F94，跳回的位置剛好是對的，但 CS 和 EFLAGS 兩個 dword 留在堆疊上，ESP 少了 8；"
            "kernel_main 用 EBP 存取自己的東西，結尾的 leave 把 ESP 還原成 EBP，錯位就消失了；EFLAGS 沒被還原，Step 7 開中斷之後就會出事")
    def stack(x, title, popped, left):
        f.text(x, 24, title, "s-head")
        items = ["EFLAGS", "CS 0x08", "EIP 0x7F94"]
        for i, it in enumerate(items):
            y = 36 + i * 40
            p = it in popped
            f.labeled(x, y, 180, 34, it, role="cpu" if p else None, dashed=not p, title_cls="s-key")
            f.text(x + 190, y + 22, "彈出" if p else "留在堆疊上", "s-sm")
        f.text(x, 176, left[0], "s-sm")
        f.text(x, 196, left[1], "s-sm")
    stack(20, "iret（正確）", ["EFLAGS", "CS 0x08", "EIP 0x7F94"],
          ("ESP 回到被打斷之前", "EFLAGS（含 IF）也還原了"))
    stack(470, "ret（實驗）", ["EIP 0x7F94"], ("跳回 0x7F94：位置剛好對", "ESP 少了 8 bytes、IF 沒還原"))
    f.labeled(470, 214, 410, 40, "kernel_main 結尾 leave：mov %ebp,%esp；pop %ebp", "ESP 從 EBP 還原，多出的 8 bytes 一起丟掉",
              role="c", title_cls="s-mono")
    f.text(20, 290, "這一章 IF 一直是 0，看不出 EFLAGS 沒還原的後果；QEMU 結束碼 124 是 timeout 停的，沒有 triple fault。", "s-sm")
    return figure(f, "<code>ret</code> 代替 <code>iret</code> 在這一章沒出事，是因為兩個巧合：EIP 剛好在最上面、呼叫者剛好用 <code>leave</code> 收尾。規則不能靠「跑起來沒事」來驗證。")


FIGS = {"f-trapfault": f_trapfault, "f-kinds": f_kinds, "f-gate": f_gate, "f-shapes": f_shapes, "f-common": f_common,
        "f-errcode": f_errcode, "f-iret": f_iret}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
