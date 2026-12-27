#!/usr/bin/env python3
"""寫作用：產生 Step 20 章裡的機制圖，寫進 docs/_build/src/step20.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step20.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step20.py f-tree     # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step20.body.html"


# ---------------------------------------------------------------- 行程樹
def f_tree():
    f = Fig("f-tree", 330, "開機測試的行程樹：pid 0（kernel）spawn 了 SPAWN.ELF（pid 11）；SPAWN 又 spawn 了四份 COUNTER："
            "12、13、14 由它自己 wait，15 它沒有等就結束了。SPAWN 結束時 15 變成孤兒，父行程改成 pid 0，"
            "由 pid 0 的 process_reap_orphans 收")
    f.labeled(360, 30, 180, 44, "pid 0：kernel", role="asm")
    f.labeled(360, 120, 180, 44, "pid 11：SPAWN.ELF", role="c")
    f.line(450, 78, 450, 116)
    kids = [(40, "12：COUNTER", "SPAWN wait 它"), (250, "13：COUNTER", "SPAWN wait 它"),
            (460, "14：COUNTER", "SPAWN wait 它"), (670, "15：COUNTER", "SPAWN 沒等")]
    for x, t, sub in kids:
        role = "dev" if "15" not in t else "bios"
        f.labeled(x, 220, 190, 50, t, sub=sub, role=role)
        f.line(450, 168, x + 95, 216)
    f.path("M765,216 C765,120 640,52 546,52", dashed=True)
    f.text(772, 118, "SPAWN 結束後：", "s-sm")
    f.text(772, 136, "15 的父行程改成 0", "s-sm")
    f.text(20, 304, "每一條實線是「誰 spawn 了誰、誰能 wait 誰」；虛線是 process_exited 把孤兒交給 pid 0。", "s-sm")
    return figure(f, "spawn 長出一棵行程樹。父行程有責任收它的子行程；它先走的話，責任交給樹根。")


# ---------------------------------------------------------------- spawn 與 fork + exec
def f_spawn():
    f = Fig("f-spawn", 330, "Unix 用兩個 system call 啟動程式：fork 複製一份呼叫者（位址空間、fd 表），子行程再呼叫 exec "
            "把自己的位址空間換成新的程式。myVibeOS 的 spawn 一次做完：建一份新的 page directory、載入 ELF、"
            "建 task、記下父行程，回傳 pid；子行程從新程式的進入點開始，不繼承呼叫者的記憶體")
    f.text(20, 26, "Unix：fork + exec", "s-head")
    steps = [("fork()", "複製位址空間、fd 表"), ("子行程：exec(\"cat\")", "丟掉剛複製的位址空間、載入 cat"),
             ("父行程：waitpid()", "收結束碼")]
    for i, (t, sub) in enumerate(steps):
        f.labeled(20 + i * 290, 40, 270, 52, t, sub=sub, role="dev")
        if i:
            f.line(20 + i * 290 - 16, 66, 20 + i * 290 - 4, 66)
    f.text(20, 136, "myVibeOS：spawn", "s-head")
    steps = [("spawn(\"COUNTER.ELF\")", "新的 pd、載入、建 task、記父行程"), ("子行程從 entry 開始", "fd 表空的、記憶體全新"),
             ("父行程：wait(pid)", "收結束碼")]
    for i, (t, sub) in enumerate(steps):
        f.labeled(20 + i * 290, 150, 270, 52, t, sub=sub, role="c")
        if i:
            f.line(20 + i * 290 - 16, 176, 20 + i * 290 - 4, 176)
    f.text(20, 240, "fork + exec 的好處：在 fork 與 exec 之間，子行程還是父行程的程式碼，可以先關 fd、重導向、換工作目錄。", "s-sm")
    f.text(20, 264, "代價：fork 要複製整個位址空間（所以有 copy-on-write），而 exec 馬上又把它丟掉。", "s-sm")
    f.text(20, 288, "spawn（POSIX 的 posix_spawn、Windows 的 CreateProcess）一步到位，重導向之類的設定改用參數帶進去。", "s-sm")
    f.text(20, 312, "myVibeOS 沒有 copy-on-write，也還不需要重導向：spawn 比較簡單。", "s-sm")
    return figure(f, "spawn 是 fork + exec 合成一步：省掉複製，代價是子行程拿不到「exec 之前先做點事」的機會。")


# ---------------------------------------------------------------- 誰能 wait 誰
def f_echild():
    f = Fig("f-echild", 290, "wait 的權限：父行程等自己的子行程可以；等已經收走的子行程、等 pid 0、等自己、等兄弟行程都回 -10（ECHILD）；"
            "孤兒交給 pid 0 之後，pid 0 可以等它。process_wait 在行程表裡找 pid 相同、而且 parent 是呼叫者的那一格")
    rows = [("SPAWN wait(12)，12 還沒收", "0：拿到結束碼", "c"), ("SPAWN wait(12)，已經收過一次", "-10：行程表裡已經沒有它", "bios"),
            ("SPAWN wait(0)", "-10：pid 0 不是它的子行程", "bios"), ("SPAWN wait(自己)", "-10：自己不是自己的子行程", "bios"),
            ("12 wait(13)（兄弟）", "-10：parent 是 11 不是 12", "bios"), ("pid 0 wait(15)（孤兒）", "0：parent 已經改成 0", "c")]
    for i, (who, res, role) in enumerate(rows):
        y = 30 + i * 38
        f.labeled(20, y, 380, 32, who, role="asm", title_cls="s-sm")
        f.labeled(420, y, 460, 32, res, role=role, title_cls="s-sm")
    f.text(20, 276, "只看兩個欄位：procs[i].pid == pid、procs[i].parent == 呼叫者的 pid。兩個都對才等。", "s-sm")
    return figure(f, "wait 只對自己的子行程有效。這不只是禮貌：等自己會永遠等下去，等別人的孩子會搶走它父親的結束碼。")


# ---------------------------------------------------------------- 行程的狀態
def f_states():
    f = Fig("f-states", 330, "行程的生命：spawn 之後是 READY 與 RUNNING 之間輪流；exit（或被殺）之後變成 ZOMBIE，"
            "PCB 和結束碼還留著；父行程 wait 收走結束碼之後，reap 回收 PCB 與 kernel 堆疊，process_wait 還掉頁。"
            "父行程先結束的話，process_exited 把它標成孤兒，pid 0 的 process_reap_orphans 替它 wait")
    f.labeled(20, 60, 150, 50, "spawn", sub="建 pd、載入、建 task", role="dev")
    f.labeled(220, 30, 150, 44, "READY", role="c")
    f.labeled(220, 100, 150, 44, "RUNNING", role="c")
    f.path("M260,78 L260,96")
    f.path("M330,96 L330,78")
    f.line(174, 85, 216, 70)
    f.labeled(430, 66, 170, 52, "ZOMBIE", sub="結束碼還在、頁還在", role="bios")
    f.line(374, 122, 426, 98)
    f.text(372, 150, "exit / 被殺", "s-sm")
    f.labeled(660, 30, 200, 44, "父行程 wait", sub=None, role="asm", title_cls="s-sm")
    f.labeled(660, 110, 200, 44, "孤兒：pid 0 替它 wait", role="asm", title_cls="s-sm")
    f.line(604, 84, 656, 56)
    f.line(604, 100, 656, 128)
    f.labeled(640, 200, 220, 52, "回收", sub="reap：PCB、堆疊；pd_destroy：頁", role="dev")
    f.path("M860,52 L884,52 L884,226 L864,226")
    f.line(760, 158, 760, 196)
    f.text(20, 280, "zombie 不是錯誤，是一個必要的等待區：結束碼要有地方放，直到有人來拿。", "s-sm")
    f.text(20, 304, "沒有人來拿的 zombie 就是漏掉的資源：myVibeOS 的行程表只有 8 格，漏 8 個就再也開不了程式。", "s-sm")
    return figure(f, "從 exit 到真正回收之間隔著一次 wait。誰來 wait，決定了這個行程會不會被漏掉。")


# ---------------------------------------------------------------- 孤兒的行程表
def f_orphan():
    f = Fig("f-orphan", 300, "行程表在 SPAWN 結束前後的樣子：結束前 11 的 parent 是 0、15 的 parent 是 11；"
            "SPAWN 的 task_exit 呼叫 process_exited(11)，15 的 parent 改成 0、orphan 改成 1；"
            "15 結束之後，pid 0 的 process_reap_orphans 看到它不是活的，替它 wait、還頁，這一格空出來")
    cols = ["pid", "parent", "orphan", "狀態"]
    states = [("SPAWN 結束之前", [("11", "0", "0", "RUNNING"), ("15", "11", "0", "READY")]),
              ("process_exited(11) 之後", [("11", "0", "0", "ZOMBIE"), ("15", "0", "1", "READY")]),
              ("15 結束、pid 0 收完之後", [("11", "–", "–", "已回收"), ("15", "–", "–", "已回收")])]
    for c, (title, rows) in enumerate(states):
        x = 20 + c * 296
        f.text(x, 26, title, "s-head")
        for k, h in enumerate(cols):
            f.text(x + k * 66, 50, h, "s-sm")
        for r, row in enumerate(rows):
            y = 60 + r * 40
            changed = (c == 1 and r == 1)
            for k, v in enumerate(row):
                role = "bios" if changed and k in (1, 2) else ("c" if k == 0 else None)
                w = 60 if k < 3 else 76
                f.box(x + k * 66, y, w, 32, role=role, rx=3, faint=role is None)
                f.ctext(x + k * 66 + w / 2, y + 21, v, "s-mono" if k < 3 else "s-sm")
    f.text(20, 186, "process_exited 在 task_exit 裡呼叫（自己 exit 或被 ring 3 例外結束），task_kill 殺掉別人時也呼叫。", "s-sm")
    f.text(20, 210, "pid 0 收孤兒的時機：kernel 的 shell 每次等按鍵的空檔（wait_char），以及開機測試裡。", "s-sm")
    f.text(20, 234, "不在中斷裡收：還頁要動 PMM 與 page directory 的串列，那些沒有鎖，只能在一般的 task 裡做。", "s-sm")
    f.text(20, 270, "Unix 的做法一樣：孤兒交給 init（pid 1），init 一直在 wait 任何結束的子行程。", "s-sm")
    return figure(f, "孤兒不是沒人管，而是換人管：父行程一走，行程表就把它的子行程改掛到 pid 0 名下。")


# ---------------------------------------------------------------- read(0) 怎麼等
def f_block():
    f = Fig("f-block", 340, "read(0) 沒有按鍵時怎麼等：int 0x80 進 kernel 時 IF = 0；read_console 看緩衝區是空的，"
            "執行 sti; hlt：CPU 開中斷、停下來；IRQ1 進來，鍵盤 handler 把 scancode 放進環狀緩衝區、送 EOI，"
            "返回到 hlt 之後的 cli；迴圈再看一次，這次拿到字元，copy_to_user 交給使用者，iret 回 ring 3。"
            "IRQ0 也可能在 hlt 期間進來，schedule 把 CPU 換給別的 task")
    lanes = [("ECHOLINE（ring 3）", 110), ("read_console（ring 0）", 340), ("CPU", 560), ("IRQ1 handler", 770)]
    for t, x in lanes:
        f.labeled(x - 100, 30, 200, 34, t, role="asm" if "CPU" not in t else "cpu", title_cls="s-sm")
        f.path(f"M{x:g},66 L{x:g},326", arrow=False, dashed=True)
    msgs = [(110, 340, 96, "read(0, buf, 16)：int 0x80，IF = 0"), (340, 560, 128, "緩衝區空的：sti; hlt"),
            (770, 560, 0, None), (560, 770, 168, "按鍵：IRQ1"), (770, 560, 204, "放進緩衝區、EOI、iret"),
            (560, 340, 236, "回到 hlt 之後：cli、再看一次"), (340, 110, 300, "有字元：copy_to_user、iret")]
    for x1, x2, y, t in msgs:
        if t is None:
            continue
        f.line(x1, y, x2 + (6 if x2 < x1 else -6), y)
        f.text(min(x1, x2) + 10, y - 6, t, "s-sm")
    f.labeled(250, 252, 180, 30, "keyboard_getchar() = 'h'", role="c", title_cls="s-sm")
    return figure(f, "阻塞的 system call 不是「一直問」，而是「睡到有事再問」：hlt 把等的時間交給中斷。")


# ---------------------------------------------------------------- sti; hlt
def f_stihlt():
    f = Fig("f-stihlt", 300, "為什麼 sti 和 hlt 要緊挨著：檢查緩衝區是空的之後，如果 sti 之後先做別的事，"
            "IRQ1 可能剛好在 sti 與 hlt 之間進來、被處理掉，接著 hlt 睡下去，要等到下一個中斷才醒，按鍵已經在緩衝區裡卻沒人看。"
            "x86 的 sti 有一條指令的延遲：sti 之後的那一條指令執行完才接受中斷，所以 sti; hlt 之間沒有空隙")
    f.text(20, 26, "錯：檢查與睡覺之間有空隙", "s-head")
    seq = [("空的？是", "c"), ("sti", "c"), ("IRQ1：按鍵進緩衝區", "bios"), ("hlt：睡著", "bios"), ("下一個中斷才醒", "bios")]
    for i, (t, role) in enumerate(seq):
        f.labeled(20 + i * 176, 40, 164, 40, t, role=role, title_cls="s-sm")
        if i:
            f.line(20 + i * 176 - 10, 60, 20 + i * 176 - 2, 60)
    f.text(20, 126, "對：sti; hlt 連在一起", "s-head")
    seq = [("空的？是（IF = 0）", "c"), ("sti; hlt", "c"), ("hlt 之後才接受 IRQ1", "dev"), ("醒來、cli、再看", "dev")]
    for i, (t, role) in enumerate(seq):
        f.labeled(20 + i * 220, 140, 208, 40, t, role=role, title_cls="s-sm")
        if i:
            f.line(20 + i * 220 - 10, 160, 20 + i * 220 - 2, 160)
    f.text(20, 220, "sti 的「一條指令延遲」（interrupt shadow）讓 hlt 在中斷被接受之前就開始等，等到的就是那一個中斷。", "s-sm")
    f.text(20, 244, "在 myVibeOS 裡錯的版本也不會永遠睡下去：IRQ0 每 10 ms 會叫醒它。但每個按鍵就可能多等 10 ms。", "s-sm")
    f.text(20, 268, "完全不開中斷（實驗）：IRQ1 和 IRQ0 都進不來，整台機器停在這個迴圈。", "s-sm")
    return figure(f, "「檢查條件」和「睡著」必須是一個不可分割的動作，否則就會錯過叫醒你的那一次。")


# ---------------------------------------------------------------- 兩個讀者
def f_readers():
    f = Fig("f-readers", 300, "兩個 task 同時從鍵盤緩衝區拿字元：kernel 的 shell 在 wait_char，某個使用者程式在 read(0)。"
            "keyboard_getchar 先讀 buf[tail]、再 tail++；如果 shell 讀完 buf[tail] 還沒 tail++ 就被 IRQ0 換走，"
            "使用者程式拿到同一個 scancode，兩邊都收到同一個字。整段關中斷之後，同一時間只有一個 task 在裡面")
    f.text(20, 26, "環狀緩衝區：head 由 IRQ1 推進，tail 由 keyboard_getchar 推進", "s-head")
    for i in range(12):
        role = "dev" if 3 <= i < 7 else None
        f.box(20 + i * 50, 40, 46, 34, role=role, rx=3, faint=role is None)
    f.text(170, 94, "tail", "s-mono")
    f.text(370, 94, "head", "s-mono")
    f.labeled(640, 36, 240, 40, "IRQ1：buf[head++] = sc", role="bios", title_cls="s-sm")
    rows = [("shell：sc = buf[tail]", "c"), ("IRQ0 → schedule", "bios"), ("ECHOLINE：sc = buf[tail]（同一個）", "c"),
            ("ECHOLINE：tail++", "c"), ("shell：tail++（跳過一個）", "bios")]
    for i, (t, role) in enumerate(rows):
        f.labeled(20 + (i % 2) * 0, 120 + i * 30, 420, 26, t, role=role, title_cls="s-sm")
    f.text(470, 140, "沒保護的話：", "s-head")
    f.text(470, 166, "同一個字給了兩個人，", "s-sm")
    f.text(470, 190, "後面沒有字的話，tail 會超過 head：整圈舊的重播。", "s-sm")
    f.text(470, 214, "Shift 的狀態也可能被改到一半。", "s-sm")
    f.text(470, 250, "現在：keyboard_getchar 整段 irq_save。", "s-sm")
    f.text(470, 274, "誰先進去誰拿，但不會拿重複。", "s-sm")
    return figure(f, "多一個讀者，原本「只有主迴圈會碰」的資料結構就需要鎖。單一 CPU 上，關中斷就是鎖。")


FIGS = {"f-tree": f_tree, "f-spawn": f_spawn, "f-echild": f_echild, "f-states": f_states, "f-orphan": f_orphan,
        "f-block": f_block, "f-stihlt": f_stihlt, "f-readers": f_readers}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        for k in sys.argv[1:]:
            print(FIGS[k]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
