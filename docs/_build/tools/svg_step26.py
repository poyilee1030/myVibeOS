#!/usr/bin/env python3
"""寫作用：產生 Step 26 章裡的機制圖，寫進 docs/_build/src/step26.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step26.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step26.py f-exec     # 只印一張

這一章的顏色：綠（dev）= 父行程，藍綠（asm）= 子行程，紫（c）= kernel 與共用的東西，橘（bios）= 出錯或碰不得的地方。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step26.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_twice():
    f = Fig("f-twice", 306, "fork 回來兩次。父行程 pid 39 呼叫 fork，進 kernel；kernel 建好 pid 40，兩條線從同一行接著跑："
            "父行程的 fork 回傳 40，走 else 那邊、呼叫 wait；子行程的 fork 回傳 0，走 if 那邊、把 value 改成 2、結束碼 7。wait 收到 7，父行程的 value 還是 1")
    lane(f, 14, 112, "父行程 pid 39")
    lane(f, 180, 112, "子行程 pid 40")
    f.labeled(30, 48, 130, 52, "value = 1", sub="fork();", role="dev", title_cls="s-mono", sub_cls="s-mono")
    f.labeled(190, 48, 130, 52, "sys_fork", sub="建 pid 40", role="c", title_cls="s-key")
    f.labeled(350, 48, 150, 52, "fork() = 40", sub="pid != 0", role="dev", title_cls="s-key", sub_cls="s-mono")
    f.labeled(530, 48, 170, 52, "wait(40)", sub="睡著", role="dev", dashed=True, title_cls="s-key")
    f.labeled(720, 48, 160, 52, "結束碼 7", sub="value 還是 1", role="dev")
    f.labeled(350, 214, 150, 52, "fork() = 0", sub="pid == 0", role="asm", title_cls="s-key", sub_cls="s-mono")
    f.labeled(530, 214, 170, 52, "value = 2", sub="return 7;", role="asm", title_cls="s-mono", sub_cls="s-mono")
    for a, b, y in ((160, 188, 74), (320, 348, 74), (500, 528, 74), (700, 718, 74), (500, 528, 240)):
        f.line(a, y, b, y)
    f.path("M255,100 L255,240 L348,240")
    f.text(268, 156, "一份 kernel 堆疊、一份 page directory", "s-sm")
    f.path("M615,214 L615,154 L800,154 L800,102")
    f.text(626, 148, "exit(7) 叫醒父行程", "s-sm")
    return figure(f, "同一行程式碼，兩個行程各回來一次，差別只有回傳值。這一章的圖：綠色是父行程、藍綠是子行程、紫色是 kernel 與共用的東西、橘色是出錯的地方。")


def f_frame():
    f = Fig("f-frame", 400, "子行程的 kernel 堆疊，由高位址往低位址：最上面是一份 struct regs，從父行程這次 system call 的現場抄來，只有 eax 改成 0；"
            "下面是返回位址 syscall_common_return，再下面是四個 0。task_switch pop 掉四個 0、ret 到 syscall_common_return，那裡 popa、iret，回到 ring 3 的 int 0x80 下一條")
    f.text(30, 24, "父行程的 kernel 堆疊", "s-head")
    f.text(350, 24, "子行程的 kernel 堆疊（新的 4 KB）", "s-head")
    rows = [("ss、useresp", 0), ("eflags、cs、eip", 0), ("eax … edi", 1), ("ds、es、fs、gs", 0)]
    for i, (t, hot) in enumerate(rows):
        y = 40 + i * 44
        f.labeled(30, y, 230, 40, t if not hot else "eax = 16（SYS_FORK）、ebx …", role="dev", title_cls="s-mono")
        f.labeled(350, y, 230, 40, t if not hot else "eax = 0、ebx …", role="asm" if not hot else "bios", title_cls="s-mono")
    f.line(262, 128, 346, 128)
    f.ctext(304, 118, "整份抄", "s-sm")
    f.text(30, 236, "struct regs：CPU 推的 5 格 + stub 推的", "s-sm")
    f.labeled(350, 220, 230, 40, "syscall_common_return", role="c", title_cls="s-mono")
    f.labeled(350, 264, 230, 40, "ebp ebx esi edi = 0", role="c", title_cls="s-mono")
    f.text(350, 326, "↑ PCB 的 esp 指在這裡", "s-sm")
    steps = [("① task_switch", "pop 四個 0、ret", 290), ("② syscall_common_return", "pop 段、popa、iret", 240), ("③ 回到 ring 3", "int 0x80 的下一條，eax = 0", 190)]
    y = 270
    f.path("M582,284 L640,284 L640,284 L650,284")
    f.labeled(652, 258, 230, 50, steps[0][0], sub=steps[0][1], role="c")
    f.labeled(652, 170, 230, 50, steps[1][0], sub=steps[1][1], role="c", title_cls="s-mono")
    f.labeled(652, 60, 230, 50, steps[2][0], sub=steps[2][1], role="asm")
    f.line(767, 258, 767, 222)
    f.line(767, 170, 767, 112)
    f.text(30, 372, "和 Step 13 的新 task 一樣是「假造」堆疊，只是這次 ret 到的不是 trampoline，而是 system call 回去的那一段。", "s-sm")
    return figure(f, "子行程沒有「呼叫 fork」：它一出生就站在 fork 正要回來的地方。")


def f_steps():
    f = Fig("f-steps", 520, "一個可寫的頁從 fork 到分開的四個時刻。一，fork 之前：父行程的 PTE 可寫，指到頁框 A。二，fork 之後：父子兩個 PTE 都是唯讀加 COW，指到同一個頁框 A，A 多一個使用者。"
            "三，子行程寫：配頁框 B、抄過去，子行程的 PTE 改成可寫、指到 B，A 的多餘使用者減一。四，父行程寫：發現 A 只剩自己在用，直接改回可寫，不用抄")
    data = [
        ("① fork 之前", ("W", "dev"), None, "A", None, "extra[A] = 0"),
        ("② fork 之後：一頁都沒抄", ("唯讀 + COW", "dev"), ("唯讀 + COW", "asm"), "A", None, "extra[A] = 1"),
        ("③ 子行程寫：#PF → 抄一頁", ("唯讀 + COW", "dev"), ("W", "asm"), "A", "B", "extra[A] = 0"),
        ("④ 父行程寫：#PF → 只剩自己，改回可寫", ("W", "dev"), ("W", "asm"), "A", "B", "extra[A] = 0"),
    ]
    for i, (title, p, c, a, b, cnt) in enumerate(data):
        y = 10 + i * 126
        lane(f, y, 116, title)
        f.labeled(40, y + 28, 230, 36, "父的 PTE：" + p[0], role=p[1])
        if c:
            f.labeled(40, y + 70, 230, 36, "子的 PTE：" + c[0], role=c[1])
        f.labeled(430, y + 28, 190, 36, "頁框 A：舊的內容", role="c")
        f.line(270, y + 46, 428, y + 46)
        if b:
            f.labeled(430, y + 70, 190, 36, "頁框 B：子的那一份", role="asm")
            f.line(270, y + 88, 428, y + 88)
        elif c:
            f.path(f"M270,{y + 88} L350,{y + 88} L350,{y + 54} L428,{y + 54}")
        f.text(660, y + 50, cnt, "s-key")
    return figure(f, "extra 記的是「多出來的」使用者：0 就是只有一個人在用。最多抄一次，第二個寫的人不用抄。")


def f_pte():
    f = Fig("f-pte", 268, "一個 32 位元的 PTE：高 20 位是頁框號碼；bit 0 是 present，bit 1 是可寫，bit 2 是 user；bit 9、10、11 CPU 不看，留給作業系統用，這裡把 bit 9 當成 COW。"
            "下面三種頁：唯讀的 text 是 P 與 U；一般可寫的資料是 P、W、U；共用中的資料是 P、U 加 COW，W 是 0")
    f.labeled(30, 44, 400, 44, "頁框號碼（20 bits）", role="c")
    bits = ["11", "10", "9", "8", "7", "6", "5", "4", "3", "2", "1", "0"]
    names = ["", "", "COW", "", "", "", "", "", "", "U", "W", "P"]
    for i, (b, n) in enumerate(zip(bits, names)):
        x = 434 + i * 37
        f.labeled(x, 44, 34, 44, n, role="bios" if n == "COW" else ("dev" if n else None), title_cls="s-sm", faint=not n)
        f.ctext(x + 17, 106, b, "s-mono")
    f.ctext(488, 32, "CPU 不看", "s-sm")
    rows = [("text（唯讀）", "P U", "寫它是錯的：殺掉"), ("一般的 data", "P W U", "直接寫"), ("fork 之後的 data", "P U COW", "寫它會 #PF，但不是錯：複製")]
    for i, (a, b, c) in enumerate(rows):
        y = 134 + i * 42
        f.text(40, y + 22, a, "s-lbl")
        f.labeled(230, y, 160, 34, b, role=["c", "dev", "bios"][i], title_cls="s-key")
        f.text(420, y + 22, c, "s-lbl")
    return figure(f, "對 CPU 來說 text 和共用中的 data 都是「唯讀」；分得出來的是 kernel，靠 bit 9。")


def f_fault():
    f = Fig("f-fault", 330, "寫入唯讀頁的 page fault 怎麼判斷。先看 error code 是不是存在而且是寫入，再看 PTE 有沒有 COW。沒有 COW 就是真的錯，印 #PF、殺掉。"
            "有 COW 再看頁框還有沒有別人在用：沒有就直接改回可寫；有就配一頁、抄過去、舊的人數減一；配不到就是記憶體不夠。前兩種都回去重做那條指令")
    f.labeled(20, 130, 150, 54, "#PF", sub="存在 + 寫入", role="c", title_cls="s-key")
    f.labeled(210, 130, 150, 54, "PTE 有 COW？", role="c")
    f.labeled(410, 130, 180, 54, "別人還在用嗎？", sub="extra[頁框] > 0", role="c", sub_cls="s-mono")
    f.labeled(640, 40, 240, 54, "改回可寫", sub="0 個新頁框", role="dev")
    f.labeled(640, 130, 240, 54, "配一頁、抄過去", sub="1 個新頁框，舊的人數 − 1", role="asm")
    f.labeled(640, 226, 240, 54, "沒有頁框：殺掉", sub="copy-on-write, out of memory", role="bios", sub_cls="s-mono")
    f.labeled(170, 240, 230, 54, "印出 #PF、殺掉", sub="寫 text 就是走這裡", role="bios")
    f.line(170, 157, 208, 157)
    f.line(360, 157, 408, 157)
    f.text(372, 148, "有", "s-lbl")
    f.line(285, 184, 285, 238)
    f.text(296, 214, "沒有", "s-lbl")
    f.path("M500,130 L500,67 L638,67")
    f.text(510, 60, "沒有", "s-lbl")
    f.line(590, 157, 638, 157)
    f.text(602, 148, "有", "s-lbl")
    f.line(760, 184, 760, 224, dashed=True)
    f.text(640, 312, "上面兩種：iret 回去，CPU 重做同一條寫入，這次成功", "s-sm", anchor="middle")
    return figure(f, "page fault 不一定是錯。這裡它是「有人要寫了」的通知。")


def f_paths():
    f = Fig("f-paths", 300, "寫入共用頁的兩條路。上面：ring 3 的程式自己寫，CPU 發出 #PF，page_fault 呼叫 cow_break。"
            "下面：程式呼叫 read，kernel 要替它寫，copy_to_user 先問 user_range_ok，它看到 PTE 是唯讀；如果沒有特別處理就回 -14。所以在這裡也呼叫 cow_break，變成可寫再繼續")
    lane(f, 14, 112, "程式自己寫：value = 2;")
    f.labeled(60, 48, 170, 50, "ring 3：mov", role="asm")
    f.labeled(290, 48, 170, 50, "#PF", sub="硬體發現唯讀", role="c", title_cls="s-key")
    f.labeled(520, 48, 340, 50, "page_fault → cow_break", sub="重做那條 mov", role="c", title_cls="s-mono")
    f.line(230, 73, 288, 73)
    f.line(460, 73, 518, 73)
    lane(f, 142, 140, "kernel 替它寫：read(fd, page, 10);")
    f.labeled(60, 176, 170, 50, "copy_to_user", role="c", title_cls="s-mono")
    f.labeled(290, 176, 170, 50, "user_range_ok", sub="軟體查表：唯讀？", role="c", title_cls="s-mono")
    f.labeled(520, 164, 340, 44, "是 COW → cow_break，然後照寫", role="asm")
    f.labeled(520, 220, 340, 44, "忘了這一步 → 回 -14（EFAULT）", role="bios")
    f.line(230, 201, 288, 201)
    f.path("M460,195 L490,195 L490,186 L518,186")
    f.path("M460,207 L490,207 L490,242 L518,242", dashed=True)
    return figure(f, "檢查使用者指標的程式碼不會觸發 #PF，它自己讀 PTE；所以它也要認得 COW。")


def f_tlb():
    f = Fig("f-tlb", 330, "fork 之後沒清 TLB 的後果。父行程剛寫過堆疊頁，TLB 裡有一筆可寫的翻譯。pd_fork 把記憶體裡的 PTE 改成唯讀加 COW，TLB 裡的還是可寫。"
            "父行程接著寫，CPU 查 TLB、直接寫進頁框 A，沒有 #PF；子行程讀到父行程改過的值。重寫一次 CR3，整個 TLB 清掉，CPU 才會去看新的 PTE")
    f.labeled(40, 40, 230, 54, "page table（記憶體裡）", sub="唯讀 + COW → A", role="c")
    f.labeled(40, 180, 230, 54, "TLB（CPU 裡的快取）", sub="可寫 → A（舊的）", role="bios")
    f.text(40, 26, "pd_fork 改了這一份", "s-sm")
    f.text(40, 256, "這一份沒有人告訴它", "s-sm")
    f.labeled(340, 180, 190, 54, "父行程：mov 到堆疊", sub="先查 TLB", role="dev")
    f.line(338, 207, 274, 207)
    f.labeled(600, 180, 270, 54, "直接寫進頁框 A", sub="沒有 #PF；子行程看到了", role="bios")
    f.line(530, 207, 598, 207)
    f.labeled(340, 40, 190, 54, "TLB 清掉之後", sub="要去查 page table", role="dev")
    f.line(338, 67, 274, 67)
    f.labeled(600, 40, 270, 54, "#PF → 複製一份再寫", sub="子行程看不到", role="asm")
    f.line(530, 67, 598, 67)
    f.text(40, 304, "把 CR3 原樣再寫一次，就會清掉整個 TLB。子行程不用：換到它的時候本來就會換 CR3。", "s-sm")
    return figure(f, "權限變嚴格的時候一定要清 TLB；變寬鬆可以不急，最壞只是多一次 #PF。")


def f_buf():
    f = Fig("f-buf", 316, "怎麼複製一頁。舊頁框 A 和新頁框 B 都可能在 4 MB 以上，kernel 沒辦法用實體位址當指標。使用者的虛擬位址同一時間只指到其中一個。"
            "所以分兩次：映射還指著 A 時，經過虛擬位址抄進 kernel 的 cow_buf；把 PTE 改指 B，再從 cow_buf 抄回同一個虛擬位址")
    f.labeled(360, 30, 180, 50, "0x40001000", sub="使用者的虛擬位址", role="c", title_cls="s-key")
    f.labeled(60, 130, 200, 50, "頁框 A", sub="舊的，大家共用", role="c")
    f.labeled(640, 130, 200, 50, "頁框 B", sub="新的，還沒有內容", role="asm")
    f.path("M360,55 L160,55 L160,128")
    f.text(172, 48, "① 現在指著 A", "s-sm")
    f.path("M540,55 L740,55 L740,128")
    f.text(620, 48, "③ 改指 B", "s-sm")
    f.labeled(350, 230, 200, 50, "cow_buf", sub="kernel 的一頁，永遠看得到", role="dev", title_cls="s-key")
    f.path("M160,180 L160,255 L348,255")
    f.text(180, 246, "② 抄出來", "s-sm")
    f.path("M552,255 L740,255 L740,182")
    f.text(640, 246, "④ 抄回去", "s-sm")
    return figure(f, "和 Step 24 搬參數同一個道理：同一時間只看得到一邊，就要有中繼站。")


def f_fd():
    f = Fig("f-fd", 300, "父子的 fd 表各有一份，但 fd 3 指到同一個 struct file，它的 refs 是 2、位移 off 是共用的。子行程讀了 10 個字，off 變 10；父行程接著讀，從 10 開始。"
            "各自 close 一次，refs 減到 0 才真的釋放")
    f.labeled(30, 40, 200, 90, "", role="dev")
    f.text(44, 62, "父行程的 fd 表", "s-lbl")
    f.text(44, 90, "files[3]", "s-mono")
    f.labeled(30, 170, 200, 90, "", role="asm")
    f.text(44, 192, "子行程的 fd 表", "s-lbl")
    f.text(44, 220, "files[3]", "s-mono")
    f.labeled(360, 90, 230, 120, "", role="c")
    f.text(376, 114, "struct file（只有一個）", "s-lbl")
    f.text(376, 142, "refs = 2", "s-key")
    f.text(376, 166, "off = 0 → 10 → 20", "s-key")
    f.text(376, 192, "f = NOTES.TXT", "s-mono")
    f.path("M232,86 L300,86 L300,136 L358,136")
    f.path("M232,216 L300,216 L300,164 L358,164")
    f.labeled(660, 60, 220, 50, "子行程 read 10", sub="\"01 how a f\"", role="asm", sub_cls="s-mono")
    f.labeled(660, 190, 220, 50, "父行程 read 10", sub="\"ile is fou\"", role="dev", sub_cls="s-mono")
    f.line(658, 100, 592, 130)
    f.line(658, 210, 592, 180)
    return figure(f, "fork 抄的是「指標」，不是開檔物件。shell 的重導向（Step 27）就靠這件事。")


def f_exec():
    f = Fig("f-exec", 352, "exec 換掉什麼、留下什麼。留下：pid、父行程、行程表的格子、fd 表、kernel 堆疊。換掉：page directory 與全部的使用者頁、程式碼、資料、堆疊、heap 的 break、名字、所有暫存器")
    f.text(30, 26, "同一個 PCB：pid 43", "s-head")
    keep = ["pid、父行程是誰", "行程表那一格", "fd 表（開著的檔案）", "kernel 堆疊"]
    for i, t in enumerate(keep):
        f.labeled(30, 40 + i * 46, 240, 38, t, role="dev")
    f.ctext(150, 246, "留下來", "s-lbl")
    f.text(330, 26, "exec 之前：FORK.ELF", "s-head")
    f.text(640, 26, "exec 之後：COUNTER.ELF", "s-head")
    swap = [("CR3：page directory", "新的一份"), ("text、data、.bss", "從磁碟載入"), ("堆疊：argc、argv", "重新排"), ("brk", "回到程式結尾"), ("eip、esp、其他暫存器", "進入點、新堆疊、0")]
    for i, (a, b) in enumerate(swap):
        y = 40 + i * 46
        f.labeled(330, y, 230, 38, a, role="bios", dashed=True)
        f.labeled(640, y, 230, 38, b, role="asm")
        f.line(560, y + 19, 638, y + 19)
    f.ctext(600, 292, "換掉", "s-lbl")
    f.text(30, 330, "所以 COUNTER 的結束碼（自己的 pid）等於當初 fork 給父行程的那個數字。", "s-sm")
    return figure(f, "行程是一個容器：exec 換內容，不換容器。")


def f_order():
    f = Fig("f-order", 300, "exec 的順序。對的：在新的 page directory 裡載入，成功了才換 PCB、行程表與 CR3，最後拆掉舊的；載入失敗就拆掉新的、回傳錯誤，舊程式什麼都沒感覺到。"
            "錯的：先拆舊的再載入，檔案不存在時，舊程式的頁框已經還掉，看起來還能跑，等別人拿到就壞了")
    lane(f, 14, 120, "先載好，再換")
    f.labeled(30, 48, 170, 52, "載進新的 pd", sub="舊的還在", role="asm")
    f.labeled(260, 48, 230, 52, "換 PCB、行程表、CR3", role="c")
    f.labeled(550, 48, 150, 52, "拆掉舊的", role="c")
    f.labeled(740, 48, 140, 52, "跑新程式", role="asm")
    for a, b in ((200, 258), (490, 548), (700, 738)):
        f.line(a, 74, b, 74)
    f.path("M115,100 L115,118 L258,118", dashed=True)
    f.text(266, 122, "載入失敗：拆掉新的，回 -2 或 -8，舊程式繼續", "s-sm")
    lane(f, 160, 120, "先拆，再載")
    f.labeled(30, 194, 170, 52, "拆掉舊的", role="bios")
    f.labeled(260, 194, 230, 52, "載進新的 pd", role="asm")
    f.labeled(550, 194, 330, 52, "檔案不存在：回去舊程式", sub="頁框已經還掉，別人拿到就壞", role="bios")
    f.line(200, 220, 258, 220)
    f.line(490, 220, 548, 220)
    return figure(f, "會失敗的事全部做完，才做不能反悔的事。")


FIGS = [f_twice, f_frame, f_steps, f_pte, f_fault, f_paths, f_tlb, f_buf, f_fd, f_exec, f_order]

if __name__ == "__main__":
    figs = {fn.__name__.replace("_", "-"): fn() for fn in FIGS}
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
