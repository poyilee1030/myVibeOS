#!/usr/bin/env python3
"""寫作用：產生 Step 44 章裡的機制圖，寫進 docs/_build/src/step44.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step44.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step44.py f-life     # 只印一張

這一章的顏色：紫（c）= 我們這一邊，綠（dev）= 對方與線上，藍綠（asm）= 序號，橘（bios）= 等待、出錯；沒有顏色 = ring 3 的程式。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step44.body.html"


def ladder(f, rows, left, right, y0=70, dy=44):
    """兩條直線（兩邊各一條），中間一個一個封包；rows：(誰送的, 封包, 左邊的狀態, 右邊的狀態)"""
    bottom = y0 + dy * len(rows)
    for x in (left, right):
        f.raw(f'<line class="axis" x1="{x}" y1="{y0 - 14}" x2="{x}" y2="{bottom - 10}"/>')
    for i, (mine, packet, a, b) in enumerate(rows):
        y = y0 + dy * i
        if packet:
            f.line(left + 4, y, right - 4, y + 14) if mine else f.line(right - 4, y, left + 4, y + 14)
            f.ctext((left + right) / 2, y - 1, packet, "s-mono")
        if a:
            f.text(left - 12, y + 12, a, "s-key", anchor="end")
        if b:
            f.text(right + 12, y + 12, b, "s-key")


def f_life():
    f = Fig("f-life", 440, "一條連線的七個封包。SYN、SYN 加 ACK、ACK 之後兩邊都是 ESTABLISHED；我們送 FIN，對方確認，對方也送 FIN，我們確認，最後我們這一邊留在 TIME_WAIT")
    f.labeled(200, 12, 120, 34, "myVibeOS", role="c")
    f.labeled(580, 12, 120, 34, "10.0.2.2", role="dev")
    ladder(f, [(1, "SYN，序號 0", "SYN_SENT", None),
               (0, "SYN+ACK，序號 0，確認 1", None, "收到了，還不確定你知道"),
               (1, "ACK，確認 1", "ESTABLISHED", "ESTABLISHED"),
               (1, "FIN+ACK，序號 1", "FIN_WAIT_1", None),
               (0, "ACK，確認 2", "FIN_WAIT_2", "CLOSE_WAIT"),
               (0, "FIN+ACK，序號 1", None, "LAST_ACK"),
               (1, "ACK，確認 2", "TIME_WAIT", "沒了")], 260, 640)
    f.text(20, 394, "上面三個封包：打招呼。下面四個：兩個方向各說一次「我說完了」，各得到一次確認。", "s-sm")
    f.text(20, 414, "中間本來是資料。這一章還不送資料，所以 SYN 之後馬上就是 FIN。", "s-sm")
    f.text(20, 434, "先關的那一邊最後留著一筆 TIME_WAIT，60 秒之後才消失。", "s-sm")
    return figure(f, "上面實跑的那七個封包。左右兩邊的字是那一刻各自記著的狀態。")


def f_know():
    f = Fig("f-know", 250, "三個封包之後，兩邊各知道什麼。第一個之後對方知道我的起始序號；第二個之後我知道對方的，也知道對方知道我的；第三個之後對方才知道我知道他的")
    f.text(20, 26, "每一個封包到了之後，誰多知道了什麼", "s-head")
    rows = (("SYN", "", "你從第幾號開始"),
            ("SYN+ACK", "你從第幾號開始；你知道我的了", ""),
            ("ACK", "", "你知道我的了"))
    f.ctext(390, 52, "我們這一邊", "s-sm")
    f.ctext(720, 52, "對方那一邊", "s-sm")
    for i, (p, a, b) in enumerate(rows):
        y = 64 + i * 46
        f.labeled(20, y, 150, 38, p, role="asm", title_cls="s-key")
        f.labeled(230, y, 320, 38, a or "—", role="c" if a else None, dashed=not a)
        f.labeled(570, y, 300, 38, b or "—", role="dev" if b else None, dashed=not b)
    f.text(20, 226, "兩個封包不夠：對方送出 SYN+ACK 之後，不知道它有沒有到。少了第三個，對方可能對著一條不存在的連線說話。", "s-sm")
    return figure(f, "四件事要知道，兩邊各兩件。SYN+ACK 一次講了兩件，所以三個封包剛好。")


def f_seq():
    f = Fig("f-seq", 200, "序號尺：SYN 是第 0 號，FIN 是第 1 號，之後下一個要收的是第 2 號。有資料的話排在 SYN 與 FIN 中間，一個 byte 一號")
    f.text(20, 26, "我們這一個方向的序號（從起始序號算起）", "s-head")
    f.labeled(20, 44, 110, 50, "0", sub="SYN", role="asm", title_cls="s-mono")
    f.labeled(134, 44, 110, 50, "1", sub="FIN", role="asm", title_cls="s-mono")
    f.labeled(248, 44, 110, 50, "2", sub="下一個", dashed=True, title_cls="s-mono")
    f.text(400, 66, "確認 2 的意思是：2 之前的我都收到了。", "s-lbl")
    f.text(400, 88, "所以 FIN 有沒有到，也看得出來。", "s-sm")
    f.labeled(20, 124, 110, 40, "SYN", role="asm")
    for i in range(6):
        f.labeled(134 + i * 74, 124, 70, 40, "資料" if i < 5 else "…", role="dev")
    f.labeled(134 + 6 * 74, 124, 110, 40, "FIN", role="asm")
    f.text(20, 188, "下一章有了資料，一個 byte 一號，排在 SYN 與 FIN 中間。FIN 有自己的號碼，才知道它是最後一個。", "s-sm")
    return figure(f, "SYN 與 FIN 沒有內容，卻各佔一號：有號碼的東西才能被確認。")


def f_wrap():
    f = Fig("f-wrap", 210, "比較兩個序號。直接比大小，繞回 0 之後會反過來；先相減、再看結果是正是負，就不受繞回的影響")
    f.text(20, 26, "序號是 32 位元，數到頂會回到 0", "s-head")
    f.labeled(20, 44, 150, 44, "0xFFFFFFFF", role="asm", title_cls="s-mono")
    f.line(170, 66, 218, 66)
    f.labeled(220, 44, 110, 44, "0", role="asm", title_cls="s-mono")
    f.text(350, 72, "0 是後面那一號", "s-lbl")
    f.labeled(20, 112, 400, 40, "0 > 0xFFFFFFFF？不是。以為 0 比較早", role="bios")
    f.labeled(440, 112, 430, 40, "0 − 0xFFFFFFFF = 1，是正的。0 比較晚", role="dev")
    f.text(20, 178, "相減的結果當成有號數：正的就是在後面，負的就是在前面。只要兩個差不到 2 GB 就不會錯。", "s-sm")
    f.text(20, 198, "起始序號跟著時鐘走，所以隨時可能靠近頂端，不是送了 4 GB 才會碰到。", "s-sm")
    return figure(f, "Step 31 的 tick_due 是同一個做法。")


def f_state():
    f = Fig("f-state", 420, "狀態圖。CLOSED 送 SYN 變成 SYN_SENT，收到 SYN 加 ACK 變成 ESTABLISHED。我們先關走 FIN_WAIT_1、FIN_WAIT_2、TIME_WAIT；對方先關走 CLOSE_WAIT、LAST_ACK；兩邊同時關經過 CLOSING")
    w, h = 150, 38
    f.labeled(375, 14, w, h, "CLOSED", title_cls="s-key", dashed=True)
    f.labeled(375, 82, w, h, "SYN_SENT", role="c", title_cls="s-key")
    f.labeled(375, 150, w, h, "ESTABLISHED", role="dev", title_cls="s-key")
    f.line(450, 52, 450, 80)
    f.text(460, 71, "connect：送 SYN", "s-sm")
    f.line(450, 120, 450, 148)
    f.text(460, 139, "收到 SYN+ACK", "s-sm")
    f.labeled(130, 226, w, h, "FIN_WAIT_1", role="c", title_cls="s-key")
    f.labeled(130, 300, w, h, "FIN_WAIT_2", role="c", title_cls="s-key")
    f.labeled(375, 300, w, h, "CLOSING", role="bios", title_cls="s-key")
    f.labeled(375, 370, w, h, "TIME_WAIT", role="bios", title_cls="s-key")
    f.labeled(640, 226, w, h, "CLOSE_WAIT", role="c", title_cls="s-key")
    f.labeled(640, 300, w, h, "LAST_ACK", role="c", title_cls="s-key")
    f.path("M375,169 L205,169 L205,224")
    f.text(214, 162, "我先關：送 FIN", "s-sm")
    f.path("M525,169 L715,169 L715,224")
    f.text(540, 162, "他先關：收到 FIN", "s-sm")
    f.line(205, 264, 205, 298)
    f.text(214, 286, "收到 ACK", "s-sm")
    f.path("M280,245 L450,245 L450,298")
    f.text(290, 238, "先收到他的 FIN", "s-sm")
    f.path("M205,338 L205,389 L373,389")
    f.text(214, 382, "收到 FIN", "s-sm")
    f.line(450, 338, 450, 368)
    f.text(460, 358, "收到 ACK", "s-sm")
    f.line(715, 264, 715, 298)
    f.text(724, 286, "我也關：送 FIN", "s-sm")
    f.path("M790,319 L850,319 L850,33 L527,33", dashed=True)
    f.text(640, 356, "收到 ACK 就沒了", "s-sm")
    f.path("M375,395 L60,395 L60,33 L373,33", dashed=True)
    f.text(70, 27, "60 秒之後", "s-sm")
    return figure(f, "每一個箭頭不是程式做了一件事，就是收到一個封包。同一個封包，在不同狀態有不同的意思。")


def f_refuse():
    f = Fig("f-refuse", 250, "收到不屬於任何連線的封包。是 RST 就不理；帶 ACK 的，用它確認過的號碼當序號回 RST；沒帶 ACK 的，序號用 0，並且確認它送的")
    f.labeled(20, 92, 170, 56, "沒有這條連線", sub="find 找不到", role="c")
    rows = (("收到 RST", "什麼都不回", None, None), ("收到的有 ACK（確認 5000）", "RST，序號 5000", "dev", "他自己說過 5000，認得"),
            ("收到的沒有 ACK（SYN，序號 1000）", "RST+ACK，序號 0，確認 1001", "dev", "他認得的是自己送的那一號"))
    for i, (a, b, r, why) in enumerate(rows):
        y = 14 + i * 78
        f.labeled(260, y, 280, 50, a, role="asm")
        f.line(190, 120, 258, y + 25)
        f.labeled(590, y, 290, 50, b, sub=why, role=r, dashed=r is None)
        f.line(540, y + 25, 588, y + 25)
    return figure(f, "RST 誰都寄得出來，所以收的人會看序號。用他認得的號碼，他才會信。")


def f_own():
    f = Fig("f-own", 270, "close 之前：fd 指到開檔物件，再指到 socket，再指到連線表的一格。close 之後前三個都還回去了，連線表那一格還在，狀態是 TIME_WAIT，由 netd 看著時間")
    for i, (name, done) in enumerate((("close 之前", 0), ("close 之後", 1))):
        y = 20 + i * 104
        f.text(20, y + 14, name, "s-head")
        for k, (a, b) in enumerate((("fd 3", "行程的表"), ("struct file", "heap"), ("struct socket", "heap"))):
            f.labeled(20 + k * 170, y + 26, 140, 50, a, sub="還回去了" if done else b, dashed=bool(done), title_cls="s-key", role=None if k == 0 or done else "c")
            if not done:
                f.line(160 + k * 170, y + 51, 188 + k * 170, y + 51)
        f.labeled(530, y + 26, 180, 50, "連線表的一格", sub="TIME_WAIT" if done else "ESTABLISHED", role="bios" if done else "dev")
    f.labeled(760, 150, 110, 50, "netd", sub="看時間", role="c", title_cls="s-key")
    f.line(758, 175, 712, 175)
    f.text(20, 250, "close 在 reap 裡也會被呼叫，那裡不能睡，所以它不能等對方說再見。它只送一個 FIN、寫下「程式不要了」。", "s-sm")
    return figure(f, "連線比 fd 活得久，所以是兩個東西。")


def f_tw():
    f = Fig("f-tw", 262, "為什麼要留 60 秒。最後一個 ACK 掉了，對方會再送一次 FIN。我們還記得這條連線，就能再回一次 ACK；忘掉的話只能回 RST，對方以為出錯了")
    f.labeled(200, 12, 120, 34, "myVibeOS", role="c")
    f.labeled(580, 12, 120, 34, "對方", role="dev")
    ladder(f, [(0, "FIN", None, "LAST_ACK"), (1, None, "TIME_WAIT", None), (0, "FIN，再送一次", None, "等不到，再問"), (1, "ACK", "還記得，再回一次", "沒了")], 260, 640)
    f.line(264, 114, 440, 121, arrow=False)
    f.text(450, 126, "✕ ACK 掉在路上", "s-lbl")
    f.text(20, 256, "另一個理由：這條連線遲到的封包可能還在路上。四個號碼太快重用的話，新的連線會收到舊的封包。", "s-sm")
    return figure(f, "先關的人留下來，因為只有他不知道最後那個 ACK 到了沒有。")


def f_netd():
    f = Fig("f-netd", 260, "netd 等三件事：網卡有封包、送給自己的佇列有東西、有期限到了。三件都睡在同一條佇列上，任何一件都叫得醒它，醒來把三件都看一遍")
    for i, (a, b, c) in enumerate((("網卡的中斷", "封包到了", "e1000_poll"), ("loop_put", "送給自己的", "ip_loop_poll"), ("PIT，或 arm", "期限到了；新的期限更早", "tcp_expire"))):
        y = 14 + i * 64
        f.labeled(20, y, 230, 50, a, sub=b, role="bios" if i == 2 else "dev" if i == 0 else "asm", title_cls="s-key" if i == 1 else "s-lbl")
        f.line(250, y + 25, 348, 103)
        f.line(560, 103, 648, y + 25)
        f.labeled(650, y, 220, 50, c, role="c", title_cls="s-key")
    f.labeled(350, 74, 210, 58, "netd 睡在 e1000_rxq", sub="最多睡到最早的期限", role="c")
    f.text(20, 226, "睡之前問一次 tcp_deadline，睡著之後就不會再問了。所以 system call 設了更早的期限時，", "s-sm")
    f.text(20, 246, "要自己把它叫醒，讓它重新問。", "s-sm")
    return figure(f, "一個 thread 管三件事，因為一個 task 一次只能睡在一條佇列上。")


def f_loop():
    f = Fig("f-loop", 250, "送給自己。上面：當場交給接收，tcp_close 送 FIN 的那一行還沒返回，自己的 FIN 已經進來改了狀態。下面：抄一份放進佇列，tcp_close 做完了，netd 才拿")
    f.text(20, 24, "當場處理", "s-head")
    x = 20
    for i, (a, b) in enumerate((("tcp_close", "送 FIN"), ("tcp_input", "收到 FIN"), ("tcp_input", "收到 ACK"))):
        f.labeled(x + i * 190, 36, 160, 46, a, sub=b, role="bios", title_cls="s-key")
        f.line(x + i * 190 + 160, 59, x + i * 190 + 188, 59)
    f.labeled(590, 36, 280, 46, "返回，接著寫狀態", sub="看到 CLOSE_WAIT，以為是對方先關", role="bios")
    f.text(20, 128, "排進佇列", "s-head")
    f.labeled(20, 140, 160, 46, "tcp_close", sub="送 FIN、寫狀態", role="c", title_cls="s-key")
    f.line(180, 163, 208, 163)
    f.labeled(210, 140, 160, 46, "loop_head", sub="抄一份", role="asm", title_cls="s-key")
    f.line(370, 163, 398, 163)
    f.labeled(400, 140, 160, 46, "netd", sub="一次拿一個", role="c", title_cls="s-key")
    f.line(560, 163, 588, 163)
    f.labeled(590, 140, 280, 46, "tcp_input", sub="狀態已經是 FIN_WAIT_1", role="c", title_cls="s-key")
    f.text(20, 216, "網卡本來就是這樣：送出去的東西，回答一定是之後由 netd 拿進來。自己跟自己說話，也要裝成這樣。", "s-sm")
    f.text(20, 236, "ping 與 UDP 沒事，因為它們收到之後不會再改寄的人的狀態。", "s-sm")
    return figure(f, "同一件事做到一半，不要讓它的回答插進來。")


ALL = {"f-life": f_life, "f-know": f_know, "f-seq": f_seq, "f-wrap": f_wrap, "f-state": f_state, "f-refuse": f_refuse,
       "f-own": f_own, "f-tw": f_tw, "f-netd": f_netd, "f-loop": f_loop}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
