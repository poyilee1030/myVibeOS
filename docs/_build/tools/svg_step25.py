#!/usr/bin/env python3
"""寫作用：產生 Step 25 章裡的機制圖，寫進 docs/_build/src/step25.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step25.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step25.py f-lost     # 只印一張

這一章的顏色：綠（dev）= 正在跑，紫（c）= kernel 與中斷，藍綠（asm）= 睡著、wait queue，橘（bios）= 出錯、浪費掉的。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step25.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_compare():
    f = Fig("f-compare", 300, "同樣是等 500 毫秒，兩條時間軸。上面是空轉：從頭到尾一直被換進來、看時間、讓出，實測 1583222 次。"
            "下面是睡著：換進來一次去睡，中間都不在排隊的行列裡，時間到再換進來一次，總共 2 次")
    lane(f, 14, 110, "空轉（Step 24 為止）")
    for i in range(52):
        f.raw(f'<rect class="s-box r-bios" x="{110 + i * 14.4:g}" y="46" width="9" height="36" rx="2"/>')
    f.text(110, 108, "換進來 → 看時間 → 還沒到 → 讓出 → 換進來 …　　實測 1,583,222 次", "s-lbl")
    lane(f, 140, 110, "睡著（這一章）")
    f.box(110, 172, 12, 36, "dev", rx=2)
    f.labeled(126, 172, 716, 36, "blocked：排程看不到它，CPU 給別人用（或 hlt）", role="asm", dashed=True, faint=True)
    f.box(846, 172, 12, 36, "dev", rx=2)
    f.text(110, 234, "① 去睡", "s-lbl")
    f.text(858, 234, "② 時間到，IRQ0 叫醒　　實測 2 次", "s-lbl", anchor="end")
    f.line(110, 272, 858, 272)
    f.text(110, 292, "0 ms", "s-mono")
    f.text(858, 292, "500 ms", "s-mono", anchor="end")
    return figure(f, "等待本身不需要 CPU。這一章的圖：綠色是正在跑、紫色是 kernel 與中斷、藍綠是睡著與 wait queue、橘色是浪費掉或出錯的地方。")


def f_states():
    f = Fig("f-states", 330, "task 的四個狀態。READY 被 schedule 選中變成 RUNNING；時間片用完或讓出，回到 READY；"
            "RUNNING 呼叫 sleep_on 變成 BLOCKED；別人呼叫 wake 把 BLOCKED 改成 READY，不是直接改成 RUNNING；RUNNING 結束變成 ZOMBIE")
    f.labeled(60, 60, 200, 60, "READY", sub="排隊等 CPU", title_cls="s-key")
    f.labeled(440, 60, 200, 60, "RUNNING", sub="同一時間只有一個", role="dev", title_cls="s-key")
    f.labeled(250, 230, 200, 60, "BLOCKED", sub="掛在一條 wait queue 上", role="asm", title_cls="s-key")
    f.labeled(740, 60, 140, 60, "ZOMBIE", sub="等人收結束碼", role="bios", title_cls="s-key")
    f.line(260, 78, 438, 78)
    f.ctext(349, 68, "schedule 選中它", "s-sm")
    f.line(440, 104, 262, 104)
    f.ctext(349, 124, "時間片用完、yield", "s-sm")
    f.line(640, 90, 738, 90)
    f.ctext(689, 80, "exit", "s-sm")
    f.path("M540,120 L540,260 L452,260")
    f.text(552, 200, "sleep_on：自己走的", "s-lbl")
    f.path("M248,260 L160,260 L160,122")
    f.text(148, 200, "wake：別人叫的", "s-lbl", anchor="end")
    f.text(470, 296, "schedule 只看 READY：在這裡的 task 一個時鐘週期都不用", "s-sm")
    return figure(f, "多了一個狀態、兩條邊。醒來是回去排隊，不是馬上跑。")


def f_queue():
    f = Fig("f-queue", 360, "所有 task 仍然串成一個環：pid 0、shell、producer、consumer、nap。環上每個 PCB 都有狀態。"
            "另外有兩條 wait queue，用 PCB 裡的 wait_next 串起來：鍵盤的 readers 上睡著 shell，計時器的 sleepers 上睡著 nap 與 producer")
    f.text(20, 26, "所有 task 的環（t->next）：schedule 沿著它找下一個 READY", "s-head")
    names = [("pid 0", "READY", None), ("shell", "BLOCKED", "asm"), ("wc", "RUNNING", "dev"), ("nap", "BLOCKED", "asm"), ("nap2", "BLOCKED", "asm")]
    for i, (n, st, role) in enumerate(names):
        x = 30 + i * 172
        f.labeled(x, 46, 140, 56, n, sub=st, role=role, title_cls="s-key", sub_cls="s-mono")
        if i < 4:
            f.line(x + 140, 74, x + 170, 74)
    f.path("M788,102 L788,122 L100,122 L100,104")
    f.text(20, 170, "wait queue（t->wait_next）：等同一件事的人", "s-head")
    f.labeled(30, 190, 190, 50, "keyboard.c: readers", sub="IRQ1 會叫醒", role="c", title_cls="s-mono")
    f.labeled(280, 190, 120, 50, "shell", role="asm", title_cls="s-key")
    f.line(220, 215, 278, 215)
    f.text(412, 220, "→ 0", "s-mono")
    f.labeled(30, 270, 190, 50, "task.c: sleepers", sub="IRQ0 會叫醒", role="c", title_cls="s-mono")
    f.labeled(280, 270, 120, 50, "nap", sub="wake_at 812", role="asm", title_cls="s-key", sub_cls="s-mono")
    f.labeled(450, 270, 120, 50, "nap2", sub="wake_at 950", role="asm", title_cls="s-key", sub_cls="s-mono")
    f.line(220, 295, 278, 295)
    f.line(400, 295, 448, 295)
    f.text(582, 300, "→ 0", "s-mono")
    f.text(640, 212, "睡著的還在環上（ps 看得到），", "s-sm")
    f.text(640, 232, "只是 schedule 會跳過它", "s-sm")
    return figure(f, "同一個 PCB 串在兩個地方：環是「有誰」，wait queue 是「誰在等這件事」。")


def f_wake():
    f = Fig("f-wake", 400, "shell 讀鍵盤的一次等待，三條泳道。shell：緩衝區空的，sleep_on 把自己掛上 readers、狀態改成 BLOCKED、呼叫 schedule；"
            "pid 0：沒有別人可跑，hlt。按下一個鍵：IRQ1 把 scancode 放進緩衝區，wake_all 把 shell 改成 READY、設需要重排，handler 返回，送 EOI，然後才 schedule 換到 shell。"
            "shell 從 sleep_on 裡返回，再檢查一次，這次有字了")
    lane(f, 14, 112, "shell（在 read 裡）")
    lane(f, 138, 80, "pid 0")
    lane(f, 230, 156, "IRQ1（借用 pid 0 的 kernel 堆疊跑）")
    f.labeled(30, 48, 130, 52, "① 緩衝區空的", sub="IF = 0", role="dev", sub_cls="s-mono")
    f.labeled(172, 48, 150, 52, "② sleep_on", sub="掛上去、BLOCKED", role="asm")
    f.labeled(334, 48, 340, 52, "睡著", role="asm", dashed=True, faint=True)
    f.labeled(686, 48, 190, 52, "⑦ 醒來、再看一次", sub="有字了：拿走", role="dev")
    f.line(160, 74, 170, 74)
    f.labeled(334, 160, 110, 44, "③ hlt", role=None)
    f.path("M322,88 L328,88 L328,182 L332,182")
    f.labeled(360, 262, 130, 52, "④ 讀 scancode", sub="放進環狀緩衝區", role="c")
    f.labeled(502, 262, 170, 52, "⑤ wake_all", sub="shell → READY", role="c")
    f.labeled(502, 326, 170, 48, "⑥ EOI，然後 schedule", role="c")
    f.line(400, 206, 416, 260)
    f.text(310, 238, "按下一個鍵", "s-lbl")
    f.line(490, 288, 500, 288)
    f.line(587, 314, 587, 324)
    f.path("M672,350 L780,350 L780,102")
    f.text(690, 340, "換 task", "s-sm")
    return figure(f, "叫醒（⑤）和換過去（⑥）是兩件事：中間一定要先送 EOI，不然鍵盤與計時器的中斷都進不來。")


def f_lost():
    f = Fig("f-lost", 372, "lost wakeup。上半：檢查 count 等於 0 之後、睡下去之前有空隙，生產者剛好在這時 sem_up：count 變 1，wake_one 看到 queue 是空的，什麼都沒做；"
            "消費者接著才睡下去，再也沒有人叫它。下半：檢查和睡下去包在同一段關中斷裡，sem_up 只能發生在它們之前或之後，兩種都對")
    f.text(20, 26, "檢查與睡著之間有空隙", "s-head")
    f.labeled(30, 42, 190, 50, "消費者：count == 0？", sub="是，要睡", role="dev")
    f.labeled(250, 42, 220, 50, "空隙：被換走", sub="這時中斷是開的", role="bios", dashed=True)
    f.labeled(500, 42, 180, 50, "消費者：sleep_on", sub="count 明明是 1", role="asm")
    f.labeled(710, 42, 170, 50, "永遠睡下去", sub="沒有人會再叫", role="bios")
    for a, b in ((220, 248), (470, 498), (680, 708)):
        f.line(a, 67, b, 67)
    f.labeled(230, 118, 260, 50, "生產者：sem_up", sub="count = 1；queue 上沒有人，不用叫", role="dev")
    f.line(360, 94, 360, 116)
    f.text(20, 216, "檢查與睡著在同一段關中斷裡", "s-head")
    f.box(230, 232, 440, 76, "asm")
    f.text(244, 250, "IF = 0：別人插不進來", "s-sm")
    f.labeled(244, 258, 190, 40, "count == 0？", role="dev", title_cls="s-mono")
    f.labeled(466, 258, 190, 40, "sleep_on", role="asm", title_cls="s-mono")
    f.line(434, 278, 464, 278)
    f.labeled(20, 246, 180, 50, "sem_up 先發生", sub="count 是 1：不用睡", role="dev")
    f.labeled(700, 246, 180, 50, "sem_up 後發生", sub="queue 上有人：叫醒", role="dev")
    f.line(200, 271, 228, 271)
    f.line(700, 271, 672, 271)
    f.text(20, 346, "單一 CPU 上「不會被插隊」就是關中斷。中斷不會一直關著：schedule 換過去的 task 會還原它自己的 IF。", "s-sm")
    return figure(f, "叫醒不會被記下來：queue 上沒有人的時候，wake 就只是什麼都沒發生。")


def f_ticks():
    f = Fig("f-ticks", 250, "sleep(15) 換成 tick。一個 tick 10 毫秒。在 tick 100 之後 7 毫秒呼叫：15 毫秒進位成 2 個 tick，"
            "如果只等 2 個 tick，在 tick 102 醒來，只睡了 13 毫秒；多加 1，在 tick 103 醒來，睡了 23 毫秒，不會比要求的短")
    x0, step = 60, 190
    f.line(x0 - 20, 110, 880, 110)
    for i in range(5):
        x = x0 + i * step
        f.line(x, 98, x, 122, arrow=False)
        f.ctext(x, 142, f"tick {100 + i}", "s-mono")
        if i < 4:
            f.ctext(x + step / 2, 128, "10 ms", "s-sm")
    c = x0 + 0.7 * step
    f.labeled(c - 60, 24, 120, 34, "呼叫 sleep(15)", role="dev")
    f.line(c, 58, c, 106)
    w = c + 1.5 * step
    f.line(w, 74, w, 106, dashed=True)
    f.ctext(w, 66, "要求：至少到這裡", "s-sm")
    f.box(c, 168, 1.3 * step, 26, "bios")
    f.ctext(c + 0.65 * step, 186, "等 2 個 tick：13 ms，太短", "s-sm")
    f.box(c, 206, 2.3 * step, 26, "asm")
    f.ctext(c + 1.15 * step, 224, "等 2 + 1 個 tick：23 ms", "s-sm")
    return figure(f, "計時器只在刻度上叫人，而你一定是在兩個刻度之間開始睡的，所以進位之後還要再加 1。")


def f_idle():
    f = Fig("f-idle", 300, "pid 0 的迴圈：收孤兒，然後看環上有沒有別的 READY。有就 schedule 讓出；沒有，表示大家都睡著了，hlt 到下一個中斷。"
            "中斷可能叫醒了某個人，回到迴圈開頭。pid 0 永遠不會是 BLOCKED")
    f.labeled(40, 110, 170, 56, "收孤兒", sub="process_reap_orphans", role="c", sub_cls="s-mono")
    f.labeled(280, 110, 200, 56, "有別的 READY 嗎？", sub="關著中斷看", role="c")
    f.labeled(580, 40, 280, 56, "schedule：讓給它", sub="輪回來時再繼續", role="dev")
    f.labeled(580, 180, 280, 56, "sti; hlt", sub="CPU 停下來，直到下一個中斷", role="asm", title_cls="s-key")
    f.line(210, 138, 278, 138)
    f.path("M480,128 L530,128 L530,68 L578,68")
    f.text(500, 58, "有", "s-lbl")
    f.path("M480,148 L530,148 L530,208 L578,208")
    f.text(486, 224, "都睡著了", "s-lbl")
    f.path("M720,40 L720,18 L125,18 L125,108")
    f.path("M720,236 L720,270 L125,270 L125,168")
    f.text(300, 262, "IRQ0、IRQ1 可能叫醒了某個人", "s-sm")
    return figure(f, "總要有一個人永遠可以跑，schedule 才一定找得到下一個；這個人叫 idle，這裡就是 pid 0。")


def f_race():
    f = Fig("f-race", 320, "兩個 task 各把同一個數字加一，時間由左到右。add1 讀到 5、被換走；add2 也讀到 5、寫回 6；add1 醒來，拿著舊的 5，寫回 6。"
            "加了兩次，只多了 1")
    lane(f, 14, 84, "add1")
    lane(f, 108, 84, "add2")
    lane(f, 202, 84, "記憶體裡的 sum")
    f.labeled(90, 38, 130, 44, "讀 sum：5", role="dev")
    f.labeled(560, 38, 180, 44, "寫 5 + 1 = 6", role="bios")
    f.labeled(236, 38, 308, 44, "被換走，手上還拿著 5", dashed=True, faint=True)
    f.labeled(250, 132, 130, 44, "讀 sum：5", role="dev")
    f.labeled(396, 132, 130, 44, "寫 6", role="dev")
    f.labeled(90, 226, 290, 44, "5", role="asm", title_cls="s-key")
    f.labeled(396, 226, 160, 44, "6", role="asm", title_cls="s-key")
    f.labeled(566, 226, 300, 44, "6（應該是 7）", role="bios", title_cls="s-key")
    f.line(155, 224, 155, 84, dashed=True)
    f.line(315, 224, 315, 178, dashed=True)
    f.line(461, 178, 461, 224)
    f.line(650, 84, 650, 224)
    f.text(90, 308, "實測：200 次加法，沒有鎖的時候少於 200", "s-sm")
    return figure(f, "讀、改、寫是三步；只要中間換得走，後寫的人就蓋掉先寫的。")


def f_mutex():
    f = Fig("f-mutex", 330, "mutex 的樣子與兩個 task 搶它的過程。struct mutex 有 owner 與一條 wait queue。add1 鎖住，owner 是 add1；"
            "add2 來鎖，owner 不是 0，睡在 q 上；add1 放開，owner 變 0、叫醒 add2；add2 醒來再看一次 owner，是 0 才拿走，不是就繼續睡")
    lane(f, 14, 84, "add1")
    lane(f, 108, 84, "add2")
    f.labeled(90, 38, 90, 44, "lock", role="dev", title_cls="s-key")
    f.labeled(190, 38, 250, 44, "讀、（被換走）、寫", role="dev")
    f.labeled(450, 38, 100, 44, "unlock", role="dev", title_cls="s-key")
    f.labeled(210, 132, 90, 44, "lock", role="dev", title_cls="s-key")
    f.labeled(310, 132, 250, 44, "睡在 m->q 上", role="asm", dashed=True)
    f.labeled(570, 132, 120, 44, "owner == 0？", role="dev", title_cls="s-mono")
    f.labeled(700, 132, 180, 44, "讀、寫", role="dev")
    f.path("M500,82 L500,130")
    f.text(510, 104, "wake_one", "s-sm")
    f.line(690, 154, 698, 154)
    f.path("M630,176 L630,196 L436,196 L436,178", dashed=True)
    f.text(642, 208, "又被別人搶先：回去睡（所以是 while）", "s-sm")
    f.text(20, 244, "struct mutex", "s-head")
    seq = [(90, 110, "owner = 0", None), (210, 330, "owner = add1", "dev"), (550, 80, "0", None), (640, 240, "owner = add2", "dev")]
    for x, w, t, role in seq:
        f.labeled(x, 256, w, 40, t, role=role, title_cls="s-mono", faint=role is None)
    f.text(90, 318, "實測：200 次加法，剛好 200", "s-sm")
    return figure(f, "拿不到就睡，放的人叫醒一個。鎖住的是「讀、改、寫」這整段，不是那個數字。")


def f_sem():
    f = Fig("f-sem", 372, "有 4 格的環狀緩衝區與兩個 semaphore。empty 是還有幾格空的，從 4 開始；full 是有幾格放了東西，從 0 開始。"
            "生產者先 down empty、放、再 up full；消費者先 down full、拿、再 up empty。放滿 4 個之後 empty 是 0，生產者睡著；消費者拿走一個，up empty 把它叫醒")
    f.labeled(20, 60, 210, 120, "", role="dev")
    f.text(34, 84, "生產者", "s-lbl")
    for i, t in enumerate(("sem_down(&empty);", "slot[…] = i;", "sem_up(&full);")):
        f.text(34, 110 + i * 24, t, "s-mono")
    f.labeled(670, 60, 210, 120, "", role="dev")
    f.text(684, 84, "消費者", "s-lbl")
    for i, t in enumerate(("sem_down(&full);", "got[…] = slot[…];", "sem_up(&empty);")):
        f.text(684, 110 + i * 24, t, "s-mono")
    for i in range(4):
        f.labeled(290 + i * 82, 90, 74, 56, str(i), role="asm", title_cls="s-key")
    f.ctext(451, 78, "slot[4]", "s-mono")
    f.line(232, 118, 286, 118)
    f.line(616, 118, 668, 118)
    f.text(20, 226, "還沒有消費者時", "s-head")
    heads = ["", "一開始", "放 1 個", "放 2 個", "放 3 個", "放 4 個", "第 5 個", "消費者拿 1 個"]
    rows = [("empty", ["4", "3", "2", "1", "0", "睡著", "0 → 1，叫醒"]), ("full", ["0", "1", "2", "3", "4", "4", "3"])]
    for c, h in enumerate(heads):
        f.ctext(66 + c * 103 + (28 if c == 7 else 0), 252, h, "s-sm")
    for r, (n, vals) in enumerate(rows):
        y = 264 + r * 48
        f.text(30, y + 25, n, "s-key")
        for c, v in enumerate(vals):
            role = "bios" if v == "睡著" else ("asm" if v.startswith("0 →") else None)
            f.labeled(122 + c * 103, y, 93 + (40 if c == 6 else 0), 40, v, role=role, title_cls="s-mono")
    return figure(f, "semaphore 是「還有幾份」：數字管要不要等，wait queue 管誰在等。")


def f_fat():
    f = Fig("f-fat", 352, "FAT 的競爭。fat.c 只有一個 sec_buf 與一個 sec_cached。pid 0 開著中斷載入程式：把磁區 70 讀進 sec_buf，還沒用就被換走；"
            "另一個行程開檔，把根目錄的磁區 3 讀進同一個 sec_buf；換回 pid 0，它把 sec_cached 寫成 70，接著拿 sec_buf 當程式碼用，裡面其實是根目錄")
    lane(f, 14, 84, "pid 0：載入程式（IF = 1）")
    lane(f, 108, 84, "另一個 task：open(\"notes.txt\")")
    lane(f, 202, 130, "fat.c 的全域變數（只有一份）")
    f.labeled(30, 40, 200, 44, "磁區 70 → sec_buf", role="dev")
    f.labeled(244, 40, 300, 44, "被 IRQ0 換走", dashed=True, faint=True)
    f.labeled(558, 40, 320, 44, "sec_cached = 70，拿 sec_buf 去用", role="bios")
    f.labeled(290, 134, 220, 44, "磁區 3（根目錄）→ sec_buf", role="dev")
    f.labeled(120, 226, 160, 40, "磁區 70 的內容", role="asm", title_cls="s-mono")
    f.labeled(300, 226, 578, 40, "磁區 3 的內容", role="bios", title_cls="s-mono")
    f.text(30, 250, "sec_buf", "s-key")
    f.labeled(120, 276, 160, 40, "（舊的）", title_cls="s-mono", faint=True)
    f.labeled(300, 276, 250, 40, "3", role="asm", title_cls="s-mono")
    f.labeled(558, 276, 320, 40, "70：從此一直是錯的", role="bios", title_cls="s-mono")
    f.text(30, 300, "sec_cached", "s-key")
    f.line(222, 86, 240, 224)
    f.line(400, 180, 400, 224)
    f.line(720, 86, 720, 274)
    return figure(f, "快取說「我裝的是磁區 70」，裝的卻是別的。錯的內容會一直被拿來用，直到換下一個磁區。（70 是舉例的磁區號。）")


def f_layer():
    f = Fig("f-layer", 372, "鎖要在哪一層拿。上層是 file_read、process_spawn、sys_readdir，在這裡拿 fat_lock，CR3 是呼叫者自己的；"
            "中間 elf_load 第二趟把 CR3 換成新程式的；下層是 fat_read、read_sector。如果在 fat_read 裡才拿鎖、拿不到而睡著，醒來時 schedule 把 CR3 換回呼叫者的，接下來寫 0x40000000 就寫進呼叫者自己的程式")
    f.labeled(30, 30, 400, 50, "file.c、process_spawn、sys_readdir", sub="在這裡拿 fat_lock：睡著也沒關係", role="asm")
    f.labeled(30, 130, 400, 50, "elf_load 第二趟", sub="paging_switch(新程式)", role="c", sub_cls="s-mono")
    f.labeled(30, 230, 400, 50, "fat_read → read_sector", sub="讀進 0x40000000…", role="c", sub_cls="s-mono")
    f.line(230, 80, 230, 128)
    f.line(230, 180, 230, 228)
    f.text(480, 30, "CR3 指著誰", "s-head")
    f.labeled(480, 40, 180, 34, "呼叫者", role="dev")
    f.labeled(480, 138, 180, 34, "新程式", role="asm")
    f.labeled(480, 238, 180, 34, "新程式", role="asm")
    f.labeled(30, 306, 400, 48, "✗ 在這裡才拿鎖，拿不到而睡著", role="bios")
    f.line(230, 280, 230, 304, dashed=True)
    f.labeled(480, 306, 400, 48, "醒來：schedule 換回 task->cr3 = 呼叫者", sub="接著寫 0x40000000：呼叫者的 text，唯讀 → #PF 停機", role="bios")
    f.line(430, 330, 478, 330)
    return figure(f, "會睡的東西要在「狀態都正常」的地方拿。elf_load 中途借用了別人的 CR3，那一段裡不能睡。")


def f_step():
    f = Fig("f-step", 300, "用單步把競爭逼出來。pmm_alloc_frame 編譯出來是幾十條指令：找到空格、標成用掉、回傳。"
            "第 k 輪在第 k 條指令之後，CPU 因為 TF 等於 1 發出例外，handler 在那裡再要一頁，假裝是被換進來的另一個 task。"
            "落在看到空格與標成用掉之間，兩邊拿到同一頁：22 個位置會出事。加了關中斷之後，那一段 IF 等於 0，IRQ0 進不來，handler 就不插隊")
    f.text(20, 26, "修正前：每一格是 pmm_alloc_frame 的一條指令", "s-head")
    for i in range(36):
        bad = 7 <= i < 29
        f.raw(f'<rect class="s-box {"r-bios" if bad else "r-c"}" x="{30 + i * 23}" y="42" width="19" height="36" rx="3"/>')
    f.ctext(100, 98, "還沒看", "s-sm")
    f.ctext(445, 98, "在這 22 條之後插隊：兩個人拿到同一頁", "s-lbl")
    f.ctext(785, 98, "已經標成用掉", "s-sm")
    f.labeled(300, 118, 290, 40, "#DB 的 handler：也來要一頁", role="dev")
    f.line(445, 116, 445, 104)
    f.text(20, 200, "修正後：irq_save 到 irq_restore 之間 IF = 0", "s-head")
    for i in range(36):
        f.raw(f'<rect class="s-box {"r-asm" if 4 <= i < 33 else "r-c"}" x="{30 + i * 23}" y="214" width="19" height="36" rx="3"/>')
    f.ctext(455, 272, "這一段 IRQ0 進不來：不會有人插隊", "s-lbl")
    return figure(f, "機率很小的錯，用單步變成每一條指令都試一次。（格數是示意，22 是實測。）")


FIGS = [f_compare, f_states, f_queue, f_wake, f_lost, f_ticks, f_idle, f_race, f_mutex, f_sem, f_fat, f_layer, f_step]

if __name__ == "__main__":
    figs = {fn.__name__.replace("_", "-"): fn() for fn in FIGS}
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
