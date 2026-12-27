#!/usr/bin/env python3
"""寫作用：產生 Step 15 章裡的機制圖，寫進 docs/_build/src/step15.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step15.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step15.py f-door     # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step15.body.html"


# ---------------------------------------------------------------- 一次 system call 的路
def f_door():
    f = Fig("f-door", 340, "一次 write 的路。左邊 ring 3：hello 呼叫 write，包裝函式把號碼與參數放進 eax、ebx、ecx、edx，執行 int 0x80。"
            "中間：CPU 查 IDT 第 0x80 格（DPL 3，准），從 TSS 拿 esp0 換到 kernel 堆疊，推框架，跳到 syscall_stub。"
            "右邊 ring 0：syscall_common 存暫存器，syscall_handler 用 eax 查表，呼叫 sys_write，檢查指標、印字，回傳值寫進 regs->eax；"
            "原路返回，iret 回到 int 0x80 的下一條指令，eax 是回傳值")
    f.box(20, 30, 250, 290, role="dev", rx=8, faint=True)
    f.text(34, 52, "ring 3：hello", "s-head")
    left = [("write(1, msg, 18)", "dev"), ("eax=1 ebx=1 ecx=msg edx=18", "dev"), ("int $0x80", "dev"), ("eax = 18（或 -14）", "dev")]
    for i, (t, role) in enumerate(left):
        y = 66 + i * 62
        f.labeled(36, y, 218, 38, t, role=role, title_cls="s-mono" if i in (1, 2) else "s-lbl")
        if i in (1, 2):
            f.line(145, y - 22, 145, y - 2)
    f.box(300, 30, 270, 290, role=None, rx=8, dashed=True, faint=True)
    f.text(314, 52, "CPU", "s-head")
    mid = [("IDT[0x80]：DPL 3，准", "asm"), ("TSS.esp0 → kernel 堆疊", "bios"), ("推 ss esp eflags cs eip", "asm"),
           ("iret：彈回去、回到 ring 3", "asm")]
    for i, (t, role) in enumerate(mid):
        y = 66 + i * 62
        f.labeled(316, y, 238, 38, t, role=role)
        if i in (1, 2):
            f.line(435, y - 22, 435, y - 2)
    f.box(600, 30, 280, 290, role="c", rx=8, faint=True)
    f.text(614, 52, "ring 0：kernel", "s-head")
    right = [("syscall_stub → syscall_common", "asm"), ("syscall_handler：table[eax]", "c"), ("sys_write：檢查、印字", "c"),
             ("regs->eax = 回傳值", "c")]
    for i, (t, role) in enumerate(right):
        y = 66 + i * 62
        f.labeled(616, y, 248, 38, t, role=role)
        if i:
            f.line(740, y - 22, 740, y - 2)
    f.line(254, 209, 312, 85)
    f.line(554, 209, 612, 85)
    f.path("M616,271 C590,271 580,271 558,271")
    f.path("M316,271 C290,271 280,271 258,271")
    return figure(f, "system call 就是「使用者自己觸發的中斷」：走的是 Step 6 的 IDT、Step 14 的 TSS，差別只在這一格門准 ring 3 進來，而且 kernel 回來時帶著答案。")


# ---------------------------------------------------------------- 呼叫慣例
def f_abi():
    f = Fig("f-abi", 300, "呼叫慣例：eax 放號碼、ebx、ecx、edx 放第 1 到 3 個參數，回傳值放回 eax，負數是 -errno。"
            "例子 write(1, msg, 18)：eax = 1（SYS_WRITE）、ebx = 1（fd）、ecx = 0x400001ff（msg 的位址）、edx = 18；"
            "回來時 eax = 18。號碼表：0 exit、1 write、2 getpid、3 yield；錯誤碼 9 EBADF、14 EFAULT、22 EINVAL、38 ENOSYS")
    x = 40
    f.text(x, 24, "int 0x80 之前", "s-head")
    regs = [("eax", "1", "號碼：SYS_WRITE"), ("ebx", "1", "參數 1：fd"), ("ecx", "0x400001ff", "參數 2：buf"),
            ("edx", "18", "參數 3：len")]
    for i, (r, v, m) in enumerate(regs):
        y = 36 + i * 40
        f.text(x, y + 24, r, "s-key")
        f.box(x + 44, y, 140, 34, role="dev", rx=3)
        f.ctext(x + 114, y + 22, v, "s-mono")
        f.text(x + 196, y + 22, m, "s-sm")
    f.text(x, 228, "iret 之後", "s-head")
    f.text(x, 262, "eax", "s-key")
    f.box(x + 44, 238, 140, 34, role="c", rx=3)
    f.ctext(x + 114, 260, "18 或 -14", "s-mono")
    f.text(x + 196, 260, "寫了幾個 byte；負數 = 錯誤", "s-sm")
    bx = 520
    f.text(bx, 24, "kernel/syscall_nr.h（兩邊共用）", "s-head")
    nums = [("0", "exit(code)"), ("1", "write(fd, buf, len)"), ("2", "getpid()"), ("3", "yield()")]
    for i, (n, name) in enumerate(nums):
        y = 50 + i * 26
        f.text(bx, y, n, "s-key")
        f.text(bx + 30, y, name, "s-mono")
    errs = [("-9", "EBADF：沒有這個 fd"), ("-14", "EFAULT：指標不能用"), ("-22", "EINVAL：參數不合理"), ("-38", "ENOSYS：沒有這個號碼")]
    for i, (n, name) in enumerate(errs):
        y = 176 + i * 26
        f.text(bx, y, n, "s-key")
        f.text(bx + 40, y, name, "s-sm")
    return figure(f, "照 Linux i386 的 <code>int 0x80</code> 慣例：號碼與參數都在暫存器，不碰使用者的堆疊。號碼與錯誤碼寫在一個 kernel 與使用者程式都 include 的標頭裡。")


# ---------------------------------------------------------------- 門的 DPL
def f_gate():
    f = Fig("f-gate", 300, "IDT 的 256 格：0 到 31 是例外、32 到 47 是 IRQ，DPL 都是 0；0x80 這一格 DPL 3。"
            "ring 3 執行 int n 時，CPU 檢查 CPL 3 小於等於門的 DPL：只有 0x80 過得了，其他格 #GP。"
            "硬體中斷與例外不做這個檢查。實驗把 0x80 也設成 DPL 0：#GP，error code 0x402 = 向量 0x80 左移 3 位、加上 bit 1（IDT）")
    x0 = 40
    f.text(x0, 24, "IDT", "s-head")
    cells = [("0–31", "例外", "DPL 0", "asm"), ("32–47", "IRQ", "DPL 0", "asm"), ("48–127", "（空）", "", None),
             ("0x80", "system call", "DPL 3", "dev"), ("129–255", "（空）", "", None)]
    x = x0
    widths = [150, 150, 140, 160, 140]
    for (n, name, dpl, role), w in zip(cells, widths):
        f.box(x, 36, w - 6, 56, role=role, rx=4, faint=(role is None))
        f.ctext(x + (w - 6) / 2, 58, n, "s-mono")
        f.ctext(x + (w - 6) / 2, 78, f"{name}　{dpl}".strip(), "s-sm")
        x += w
    f.text(x0, 126, "int n 來自 ring 3：CPU 檢查 CPL（3）≤ 門的 DPL", "s-lbl")
    f.text(x0, 150, "DPL 0 的門 → #GP；只有 0x80 准。硬體中斷、例外不檢查（不然 ring 3 一被中斷就 #GP）。", "s-sm")
    f.text(x0, 190, "實驗：0x80 也設成 DPL 0 → #GP，error code 0x402", "s-head")
    bits = [("index = 0x80（第幾格）", 13, "c"), ("IDT", 1, "bios"), ("TI", 1, None), ("EXT", 1, None)]
    vals = ["0000010000000", "1", "0", "0"]
    x = x0
    for (name, w, role), v in zip(bits, vals):
        ww = w * 30
        f.box(x, 202, ww, 32, role=role, rx=0)
        f.ctext(x + ww / 2, 223, v, "s-mono")
        f.ctext(x + ww / 2, 252, name, "s-sm")
        x += ww
    f.text(x0 + 520, 223, "= 0x0402", "s-key")
    f.text(x0, 286, "error code 指出是哪一格門擋人：(0x80 << 3) | 2，bit 1 表示「索引指的是 IDT」。", "s-sm")
    return figure(f, "門的 DPL 是「誰能主動敲這扇門」。Step 6 的每一格都是 DPL 0，所以 Step 14 的程式什麼都敲不進來；這一步只開一扇。")


# ---------------------------------------------------------------- 回傳值的路
def f_ret():
    f = Fig("f-ret", 320, "回傳值怎麼回到使用者手上。kernel 堆疊上的 struct regs 裡，pusha 存的 eax 那一格原本是號碼；"
            "syscall_handler 把回傳值寫進 regs->eax，覆蓋那一格。syscall_common 的 popa 把它還原進 eax，iret 之後使用者看到的 eax 就是回傳值。"
            "實驗：不寫 regs->eax，使用者拿回的是原來的號碼：getpid 回 2、write 回 1、syscall 99 回 99")
    x = 40
    f.text(x, 24, "kernel 堆疊上的 struct regs", "s-head")
    rows = [("ss  useresp  eflags  cs  eip", "dev"), ("err_code = 0  int_no = 0x80", "asm"), ("eax", "c"),
            ("ecx  edx  ebx  esp  ebp  esi  edi", "asm"), ("ds  es  fs  gs", "asm")]
    for i, (t, role) in enumerate(rows):
        y = 36 + i * 38
        f.box(x, y, 300, 38, role=role, rx=0)
        f.ctext(x + 150, y + 24, t, "s-mono" if i != 2 else "s-key")
    f.text(x + 312, 36 + 2 * 38 + 16, "進來時 = 號碼（2）", "s-sm")
    f.text(x + 312, 36 + 2 * 38 + 34, "出去前 = 回傳值（pid）", "s-key")
    bx = 560
    f.text(bx, 24, "三步", "s-head")
    steps = [("① syscall_handler：r->eax = sys_getpid(r)", "c"), ("② syscall_common：popa", "asm"), ("③ iret：使用者的 eax = 7", "dev")]
    for i, (t, role) in enumerate(steps):
        y = 40 + i * 58
        f.labeled(bx, y, 320, 38, t, role=role)
        if i:
            f.line(bx + 160, y - 20, bx + 160, y - 2)
    f.text(x, 262, "實驗：忘了寫 r->eax → eax 還是號碼", "s-head")
    f.text(x, 288, "my pid is 2　　write(1, kernel address, 4) = 1　　syscall 99 = 99", "s-mono")
    return figure(f, "中斷框架是 kernel 與被打斷的程式之間的「信箱」：stub 存進去的，iret 之前會原樣拿出來。改了 regs 裡的哪一格，回去之後那個暫存器就變成什麼。")


# ---------------------------------------------------------------- 檢查指標
def f_trust():
    f = Fig("f-trust", 330, "user_range_ok 對 [addr, addr+len) 的每一頁檢查 PDE 與 PTE：都要存在、都要有 U/S。四個例子："
            "0x400001ff 長度 18，在程式那一頁裡，通過；0x00100000 是 kernel 的頁，PDE 沒有 U/S，拒絕，回 -14；"
            "0x40300000 在使用者區但沒有映射，PTE 不存在，拒絕；0xFFFFFFF0 長度 32，加起來溢位，拒絕")
    x = 30
    heads = ["buf", "len", "檢查到哪裡", "結果"]
    xs = [x, x + 150, x + 230, x + 640]
    for hx, h in zip(xs, heads):
        f.text(hx, 28, h, "s-head")
    rows = [("0x400001ff", "18", "PDE U ✓ → PTE U ✓（0x40000000 那一頁）", "OK：印 18 個字", "dev"),
            ("0x00100000", "4", "PDE 存在但沒有 U/S（kernel 的頁）", "-14 EFAULT", "bios"),
            ("0x40300000", "4", "PDE U ✓ → PTE 不存在（沒映射）", "-14 EFAULT", "bios"),
            ("0xFFFFFFF0", "32", "addr + len 溢位，繞回 0x10", "-14 EFAULT", "bios")]
    for i, (a, n, why, res, role) in enumerate(rows):
        y = 44 + i * 52
        f.box(x - 6, y, 860, 42, role=role, rx=4, faint=True)
        f.text(xs[0], y + 26, a, "s-mono")
        f.text(xs[1], y + 26, n, "s-mono")
        f.text(xs[2], y + 26, why, "s-sm")
        f.text(xs[3], y + 26, res, "s-key" if role == "bios" else "s-lbl")
    f.text(x, 270, "和 CPU 的規則一樣（Step 14）：兩層都要 U/S。kernel 用的是「查頁表」，不是「試試看」：", "s-sm")
    f.text(x, 292, "kernel 在 ring 0，直接讀這些位址不會被 CPU 擋：擋不住的事，只能自己先檢查。", "s-sm")
    f.text(x, 314, "（第 4 列不在 hello 的測試裡，另外實測過：-14。）", "s-sm")
    return figure(f, "CPU 只保護 ring 3 不碰 kernel；kernel 替使用者讀東西時是 ring 0，CPU 不會擋。所以 kernel 要自己代替 CPU 做一次同樣的檢查。")


# ---------------------------------------------------------------- 不檢查的後果
def f_leak():
    f = Fig("f-leak", 300, "實驗：sys_write 不檢查指標。第一個呼叫給 kernel 的位址 0x00100000：kernel 照讀，印出 4 個 byte 23 10 10 00，"
            "就是 page directory 第 0 格 0x00101023（第一張 page table 的實體位址與旗標），kernel 的資料洩漏給使用者。"
            "第二個呼叫給沒映射的 0x40300000：kernel 在 ring 0 讀它，#PF，這是 kernel 自己的錯，整台機器停機")
    x = 40
    f.text(x, 24, "① write(1, 0x00100000, 4)：洩漏", "s-head")
    bs = [("23", "#"), ("10", "^P"), ("10", "^P"), ("00", "^@")]
    for i, (b, c) in enumerate(bs):
        f.box(x + i * 62, 40, 56, 40, role="bios", rx=3)
        f.ctext(x + i * 62 + 28, 58, b, "s-mono")
        f.ctext(x + i * 62 + 28, 74, c, "s-sm")
    f.text(x + 270, 58, "= 0x00101023（小端序）", "s-key")
    f.text(x + 270, 80, "page directory[0]：第一張 page table 在 0x101000，旗標 0x23", "s-sm")
    f.text(x, 130, "② write(1, 0x40300000, 4)：kernel 自己 #PF", "s-head")
    flow = [("sys_write 在 ring 0 讀", "c"), ("#PF（kernel）", "bios"), ("不是 ring 3 的錯：停機", "bios")]
    for i, (t, role) in enumerate(flow):
        f.labeled(x + i * 280, 146, 250, 40, t, role=role)
        if i:
            f.line(x + i * 280 - 26, 166, x + i * 280 - 4, 166)
    f.text(x, 222, "#PF at 0x40300000 (not-present, read, kernel)：error code 的 U 位是 0，CPU 認為出事的是 kernel。", "s-sm")
    f.text(x, 246, "Step 14 的規則（ring 3 的錯只殺 task）幫不上忙：一個使用者程式就能讓整台機器停下來。", "s-sm")
    f.text(x, 280, "正解：先 user_range_ok，不合格就回 -14，一個 byte 都不讀。", "s-lbl")
    return figure(f, "不檢查使用者的指標，就等於把 kernel 的讀寫權借給使用者：輕則洩漏 kernel 的資料，重則讓 kernel 自己出錯停機。")


# ---------------------------------------------------------------- 執行與等待
def f_life():
    f = Fig("f-life", 330, "process_run 的時間線。上面一列是 shell（kernel task）：配頁、複製 645 bytes、task_spawn 一個 joinable 的 task、"
            "task_wait 讓出 CPU。下面一列是 hello：iret 進 ring 3、write、getpid、yield、main 回傳 7、crt0 呼叫 exit(7)，"
            "變成 zombie 但先不回收。shell 的 task_wait 看到 zombie，收走結束碼 7、清掉 joinable，再讓出一次讓 reap 回收，最後解除映射、還頁框")
    x0 = 150
    f.text(20, 70, "shell", "s-lbl")
    f.text(20, 190, "hello", "s-lbl")
    top = [("配頁、複製", 110, "asm"), ("task_spawn（joinable）", 170, "asm"), ("task_wait：讓出", 120, None),
           ("收 7", 60, "asm"), ("reap、還頁", 110, "asm")]
    x = x0
    pos = {}
    for t, w, role in top:
        if role is None:
            f.box(x, 52, w, 32, role=None, rx=3, dashed=True, faint=True)
        else:
            f.box(x, 52, w, 32, role=role, rx=3)
        f.ctext(x + w / 2, 73, t, "s-sm")
        pos[t] = x
        x += w + 6
    hx = pos["task_wait：讓出"]
    bot = [("iret → ring 3", 0, 110), ("write ×n、getpid", 0, 0), ("exit(7)", 0, 0)]
    f.box(hx, 172, 110, 32, role="dev", rx=3)
    f.ctext(hx + 55, 193, "ring 3：main()", "s-sm")
    f.box(hx + 116, 172, 70, 32, role="dev", rx=3)
    f.ctext(hx + 151, 193, "exit(7)", "s-sm")
    f.box(hx + 192, 172, 110, 32, role="bios", rx=3, faint=True)
    f.ctext(hx + 247, 193, "zombie（留著）", "s-sm")
    f.line(hx, 84, hx + 4, 168)
    f.line(hx + 302, 172, pos["收 7"] + 30, 88)
    f.text(x0, 250, "joinable：結束之後 reap 先跳過它，PCB 裡的 exit_code 才拿得到；task_wait 拿走之後才准回收。", "s-sm")
    f.text(x0, 272, "這就是 Unix 的 zombie：程式結束了，但「結束碼」還沒被父行程用 wait() 收走。", "s-sm")
    f.text(x0, 304, "自審修正：joinable 要在 task 上環「之前」設好，不然它可能在設之前就跑完、被回收。", "s-sm")
    return figure(f, "執行一個程式 = 準備記憶體、建 task、等它結束、收拾。等待的那一方用的是 Step 13 的 <code>task_yield</code>：沒有睡眠佇列，就讓出 CPU 再回來看。")


# ---------------------------------------------------------------- hello 在記憶體裡
def f_layout():
    f = Fig("f-layout", 320, "hello 在使用者區的樣子。0x40000000 起是平面二進位 645 bytes：crt0 的 _start 在最前面（呼叫 main、把回傳值交給 exit），"
            "main 在 0x40000080，字串常數在 0x400001ff 附近；整頁其餘清 0。使用者區最後一頁 0x403FF000 當堆疊，esp 從 0x40400000 往下長。"
            "中間的 4 MB 沒映射，碰到就 #PF")
    x, w = 150, 320
    regions = [("0x403FF000", "堆疊頁（esp 從 0x40400000 往下）", "dev", 44),
               ("0x40001000", "沒有映射（碰到就 #PF）", None, 60),
               ("0x40000200", "其餘清 0（.bss 也在這裡）", "dev", 34),
               ("0x400001ff", "字串常數 \"hello from ring 3\\n\"…", "dev", 34),
               ("0x40000080", "main", "c", 34),
               ("0x40000000", "crt0：call main → exit(eax)", "asm", 34)]
    y = 30
    for addr, name, role, h in regions:
        f.box(x, y, w, h, role=role, rx=2, faint=(role is None), dashed=(role is None))
        f.ctext(x + w / 2, y + h / 2 + 4, name, "s-sm")
        f.text(20, y + h / 2 + 4, addr, "s-mono")
        y += h + 4
    f.text(520, 60, "平面二進位：", "s-lbl")
    f.text(520, 84, "objcopy 把所有段排成一塊，", "s-sm")
    f.text(520, 104, "第 0 個 byte 就是 _start。", "s-sm")
    f.text(520, 140, "kernel 只要整塊複製到 0x40000000，", "s-sm")
    f.text(520, 160, "不用知道哪裡是程式、哪裡是資料。", "s-sm")
    f.text(520, 206, "代價：沒有「.bss 有多大」這種資訊，", "s-sm")
    f.text(520, 226, "程式碼與資料的權限也分不開。", "s-sm")
    f.text(520, 246, "Step 17 改用 ELF 解決。", "s-sm")
    f.text(20, 310, "位址取自 objdump（替身工具鏈）；圖不照比例。", "s-sm")
    return figure(f, "使用者程式連結在 0x40000000，kernel 照原樣放回那裡；crt0 讓「main 回來」等於「exit」。")


FIGS = {"f-door": f_door, "f-abi": f_abi, "f-gate": f_gate, "f-ret": f_ret, "f-trust": f_trust,
        "f-leak": f_leak, "f-life": f_life, "f-layout": f_layout}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(FIGS[sys.argv[1]]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
