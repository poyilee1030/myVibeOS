#!/usr/bin/env python3
"""寫作用：產生 Step 31 章裡的機制圖，寫進 docs/_build/src/step31.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step31.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step31.py f-ask      # 只印一張

這一章的顏色：紫（c）= 我們的 kernel，綠（dev）= 線上的別人，藍綠（asm）= 封包與表裡的資料，橘（bios）= 時間、出錯的地方。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step31.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_ask():
    f = Fig("f-ask", 300, "ARP 的一問一答。我們廣播：誰是 10.0.2.2？線上每一台都收到，只有 10.0.2.2 回答，而且只回給我們")
    f.labeled(20, 100, 190, 70, "10.0.2.15（我們）", sub="52:54:00:12:34:56", role="c", sub_cls="s-mono")
    for y, ip, mac, hit in ((30, "10.0.2.2", "52:55:0a:00:02:02", 1), (110, "10.0.2.3", "52:55:0a:00:02:03", 0), (190, "其他人", "不是在問我", 0)):
        f.labeled(660, y, 220, 56, ip, sub=mac, role="dev" if hit else None, dashed=not hit, sub_cls="s-mono" if ip[0] == "1" else "s-sm")
    f.line(210, 118, 656, 52)
    f.line(210, 130, 656, 134, dashed=True)
    f.line(210, 142, 656, 212, dashed=True)
    f.ctext(440, 48, "① 給所有人：10.0.2.2 是誰？告訴 10.0.2.15", "s-lbl")
    f.path("M660,78 L560,96 L212,162")
    f.ctext(330, 224, "② 只給我們：是我，52:55:0a:00:02:02", "s-lbl")
    f.text(20, 268, "問的時候不知道對方的 MAC，只好給所有人；回答的人已經從問題裡知道我們的 MAC，直接寄回來就好。", "s-sm")
    f.text(20, 288, "答案記在表裡，之後就不用再大聲問。", "s-sm")
    return figure(f, "這一章的圖：紫色是我們的 kernel、綠色是線上的別人、藍綠是資料、橘色是時間與出錯的地方。")


def f_path():
    f = Fig("f-path", 330, "這一步新增的程式在哪裡。往下送：arp_resolve、eth_send、e1000_send。往上收：e1000_irq 叫醒 netd，netd 呼叫 net_input，依類型交給 arp_input，arp_input 記下答案並叫醒在等的人")
    f.text(20, 26, "要送的人", "s-head")
    f.text(480, 26, "收的那一邊：netd", "s-head")
    for y, t, s in ((40, "arp_resolve", "查表；沒有就問、睡著等"), (130, "eth_send", "填 14 bytes 標頭"), (220, "e1000_send", "上一步寫好的")):
        f.labeled(20, y, 230, 54, t, sub=s, role="c" if y < 200 else None, dashed=y > 200, title_cls="s-key")
    f.line(135, 94, 135, 128)
    f.line(135, 184, 135, 218)
    f.line(250, 247, 398, 247)
    f.labeled(400, 220, 60, 54, "網卡", role="dev")
    f.line(460, 247, 508, 247)
    f.labeled(510, 220, 150, 54, "e1000_irq", sub="叫醒 netd", role=None, dashed=True, title_cls="s-key")
    f.line(660, 247, 698, 247)
    f.labeled(700, 220, 180, 54, "netd", sub="e1000_poll(net_input)", role="c", title_cls="s-key")
    f.line(790, 220, 790, 186)
    f.labeled(700, 130, 180, 54, "net_input", sub="看類型，分出去", role="c", title_cls="s-key")
    f.line(790, 130, 790, 96)
    f.labeled(700, 40, 180, 54, "arp_input", sub="記下來、回答別人", role="c", title_cls="s-key")
    f.line(700, 67, 602, 67)
    f.labeled(420, 40, 180, 54, "ARP 表", sub="8 格", role="asm")
    f.line(420, 67, 252, 67)
    f.ctext(336, 58, "叫醒，去看表", "s-sm")
    f.text(20, 306, "兩邊從不直接說話：netd 只寫表、叫醒人；等的人醒來自己去表裡看。虛線是上一步就有的。", "s-sm")
    return figure(f, "一去一回，中間隔著一張表。")


def f_frame():
    f = Fig("f-frame", 330, "那 42 bytes。Ethernet 標頭 14 bytes：給誰 6、誰送的 6、類型 2。ARP 28 bytes：hw 2、proto 2、長度 6 與 4、op 2、送的人的 MAC 6 與 IP 4、對方的 MAC 6 與 IP 4")
    def row(y, head, cells):
        f.text(20, y - 10, head, "s-head")
        x = 20
        for n, t, v, r in cells:
            w = 860 / sum(c[0] for c in cells) * n
            f.labeled(x, y, w - 4, 56, t, sub=v, role=r, sub_cls="s-mono")
            x += w
    row(40, "Ethernet 標頭，14 bytes：網卡只看這裡", [(6, "給誰", "ff ff ff ff ff ff", "dev"), (6, "誰送的", "52 54 00 12 34 56", "c"), (3, "類型", "08 06", "bios")])
    row(144, "ARP 前 8 bytes：在講哪兩種位址", [(3, "硬體種類", "00 01", "asm"), (3, "協定", "08 00", "asm"), (2, "MAC 長", "06", "asm"), (2, "IP 長", "04", "asm"), (4, "問或答", "00 01（問）", "bios")])
    row(248, "ARP 後 20 bytes：兩個人，各一對 MAC 與 IP", [(6, "送的人的 MAC", "52 54 00 12 34 56", "c"), (5, "送的人的 IP", "0a 00 02 0f", "c"), (6, "對方的 MAC", "00 00 00 00 00 00", "dev"), (5, "對方的 IP", "0a 00 02 02", "dev")])
    f.text(20, 324, "「對方的 MAC」填 0：那正是要問的東西。", "s-sm")
    return figure(f, "上一章寫死的 42 個數字，每一個都有名字了。")


def f_order():
    f = Fig("f-order", 270, "byte 順序。把 0x0806 這個數字存進記憶體：x86 放成 06 08，網路規定 08 06。直接存，對方讀到 0x0608。先經過 htons 變成 0x0608 再存，記憶體裡就是 08 06")
    lane(f, 12, 100, "直接存 0x0806")
    f.labeled(30, 42, 170, 54, "0x0806", sub="CPU 裡的數字", role="c", title_cls="s-key")
    f.line(200, 69, 278, 69)
    f.labeled(280, 42, 80, 54, "06", role="bios", title_cls="s-key")
    f.labeled(364, 42, 80, 54, "08", role="bios", title_cls="s-key")
    f.line(444, 69, 558, 69)
    f.ctext(500, 60, "照順序上線", "s-sm")
    f.labeled(560, 42, 310, 54, "0x0608：沒有這種東西，丟掉", sub="先到的 byte 是高位", role="dev")
    lane(f, 124, 100, "先 htons 再存")
    f.labeled(30, 154, 170, 54, "0x0608", sub="htons(0x0806)", role="c", title_cls="s-key")
    f.line(200, 181, 278, 181)
    f.labeled(280, 154, 80, 54, "08", role="asm", title_cls="s-key")
    f.labeled(364, 154, 80, 54, "06", role="asm", title_cls="s-key")
    f.line(444, 181, 558, 181)
    f.labeled(560, 154, 310, 54, "0x0806：ARP", role="dev")
    f.text(20, 252, "一個 byte 的欄位不用換；6 bytes 的 MAC 是一串 byte，不是一個數字，也不用換。", "s-sm")
    return figure(f, "x86 低位先放，網路高位先送，兩邊剛好相反。")


def f_packed():
    f = Fig("f-packed", 260, "packed 的差別。規定的版面：送的人的 IP 在位移 14。沒有 packed 時編譯器在前面補 2 bytes，讓它對齊 16，後面全部往後移 2，整個結構從 28 變成 32 bytes")
    def row(y, name, cells):
        f.text(20, y - 8, name, "s-head")
        for at, n, t, r in cells:
            f.labeled(20 + at * 26.5, y, n * 26.5 - 3, 44, t, role=r, dashed=r is None)
            f.text(22 + at * 26.5, y + 60, str(at), "s-mono")
    row(36, "規定的（packed）：28 bytes", [(0, 8, "前 8 bytes", "asm"), (8, 6, "我的 MAC", "c"), (14, 4, "我的 IP", "c"), (18, 6, "對方 MAC", "dev"), (24, 4, "對方 IP", "dev")])
    row(140, "沒寫 packed：32 bytes", [(0, 8, "前 8 bytes", "asm"), (8, 6, "我的 MAC", "c"), (14, 2, "補", None), (16, 4, "我的 IP", "c"), (20, 6, "對方 MAC", "dev"), (26, 2, "補", None), (28, 4, "對方 IP", "dev")])
    f.text(20, 236, "對方照規定的位置讀：位移 14 是「補的 0」加上我的 IP 的前半，讀到 0.0.10.0。", "s-sm")
    return figure(f, "多出來的兩個空格是編譯器好心加的。")


def f_states():
    f = Fig("f-states", 330, "一格的三種狀態。空的，有人要問變成問了還沒回；收到回答變成有答案；三次都沒回、最後一個等的人放棄，變回空的；有答案超過 60 秒，下次要用時重新問；別人主動問我們，空的直接變成有答案")
    f.labeled(30, 130, 170, 66, "FREE", sub="空的", role=None, dashed=True, title_cls="s-key")
    f.labeled(360, 130, 190, 66, "ASKING", sub="問了，還沒回", role="bios", title_cls="s-key")
    f.labeled(700, 130, 180, 66, "KNOWN", sub="有答案", role="asm", title_cls="s-key")
    f.line(200, 148, 358, 148)
    f.ctext(279, 140, "有人要問", "s-sm")
    f.line(360, 180, 202, 180)
    f.ctext(279, 198, "最後一個人放棄", "s-sm")
    f.line(550, 148, 698, 148)
    f.ctext(624, 140, "收到回答", "s-sm")
    f.line(700, 180, 552, 180)
    f.ctext(624, 198, "超過 60 秒", "s-sm")
    f.path("M115,130 L115,60 L790,60 L790,128")
    f.ctext(450, 50, "同一個網段的人主動問我們，順便記下來（有空位才記）", "s-sm")
    f.path("M790,196 L790,250 L115,250 L115,198")
    f.ctext(450, 268, "表滿了，被新的位址擠掉（最久沒用的先走，有人在等的不動）", "s-sm")
    f.text(20, 312, "少了「最後一個人放棄」那條線，那一格就停在 ASKING：沒有人在問了，還在收別人寄來的「回答」。", "s-sm")
    return figure(f, "每一個進得去的狀態都要有路出來。")


def f_two():
    f = Fig("f-two", 270, "兩個 task 等同一格。pid 74 和 75 都問 10.0.2.99，共用一格，waiters 是 2。只有先發現時間到的那個送出詢問，並把 ask_again 往後推一秒；另一個醒來看到新的時間就繼續睡")
    f.labeled(30, 40, 180, 60, "pid 74", sub="問 10.0.2.99", role="c", title_cls="s-key")
    f.labeled(30, 140, 180, 60, "pid 75", sub="問 10.0.2.99", role="c", title_cls="s-key")
    f.box(330, 40, 240, 160, role="asm")
    for i, t in enumerate(("10.0.2.99", "ASKING", "waiters = 2", "ask_again = +1 s")):
        f.ctext(450, 74 + i * 34, t, "s-key" if i != 1 else "s-lbl")
    f.line(210, 70, 328, 90)
    f.line(210, 170, 328, 150)
    f.line(570, 90, 658, 78)
    f.labeled(660, 40, 220, 70, "時間到了：我來問", sub="把 ask_again 往後推", role="bios")
    f.line(570, 150, 658, 172)
    f.labeled(660, 140, 220, 60, "時間還沒到：繼續睡", role=None, dashed=True)
    f.text(20, 238, "醒來先看的是格子裡的時間，不是自己記的，所以兩個人等，線上還是一秒只有一個問題。", "s-sm")
    f.text(20, 258, "waiters 不是 0 的格子不能拿去給別的位址用：還有人拿著指標在看它。", "s-sm")
    return figure(f, "開機測試：兩個人、三秒，一共 3 個封包，不是 6 個。")


def f_lost():
    f = Fig("f-lost", 220, "問 10.0.2.99 的時間軸。第 0、1、2 秒各送一次詢問，第 3 秒放棄，回 -113。中間都在睡")
    f.raw('<line x1="60" y1="90" x2="850" y2="90" stroke="var(--muted)" stroke-width="2"/>')
    for i, (t, s) in enumerate((("問", "0.00 s"), ("再問", "1.00 s"), ("再問", "2.00 s"))):
        x = 60 + i * 230
        f.labeled(x, 66, 60, 48, t, role="c")
        f.ctext(x + 30, 134, s, "s-mono")
        f.box(x + 64, 78, 162, 24, role=None, dashed=True, rx=3)
        f.ctext(x + 145, 95, "睡著", "s-sm")
    f.labeled(750, 66, 120, 48, "-EHOSTUNREACH", role="bios", title_cls="s-key")
    f.ctext(810, 134, "3.00 s", "s-mono")
    f.text(60, 40, "線上看得到的就是三個一樣的問題", "s-head")
    f.text(20, 176, "每次醒來只做幾行事：看答案來了沒、看時間到了沒。測試也檢查了被排到 CPU 的次數，三秒裡不超過 10 次。", "s-sm")
    f.text(20, 200, "對方沒回，也許是封包掉了，也許是根本沒有這台機器：分不出來，只能多問幾次。", "s-sm")
    return figure(f, "pcap 的時間欄位和這張圖一樣。")


def f_deadline():
    f = Fig("f-deadline", 310, "睡著但有期限。一個 task 掛在一條 wait queue 上，PCB 另外記著期限。兩種醒法：有人 wake_all，或 sched_tick 發現時間到，把它從 queue 拿下來。先到的那個把它拿掉，後到的就找不到它")
    f.labeled(340, 30, 220, 72, "睡著的 task", sub="has_deadline、wake_at", role="c")
    f.labeled(340, 150, 220, 50, "wait queue：answered", role="asm")
    f.line(450, 102, 450, 148)
    f.ctext(478, 130, "掛在", "s-sm")
    f.labeled(30, 40, 220, 60, "wake_all", sub="有人來了", role="dev", title_cls="s-key")
    f.line(250, 66, 338, 66)
    f.ctext(294, 58, "返回 0", "s-sm")
    f.labeled(650, 40, 220, 60, "sched_tick", sub="時間到了", role="bios", title_cls="s-key")
    f.line(650, 66, 562, 66)
    f.ctext(606, 58, "-110", "s-sm")
    f.text(20, 236, "以前只有 task_sleep 有期限，睡的是它專用的一條 queue，所以沒辦法「同時等答案，又等時間」。", "s-sm")
    f.text(20, 260, "期限改成記在 PCB 上，和睡在哪一條無關；sched_tick 每個 tick 看一遍所有 task。", "s-sm")
    f.text(20, 284, "兩邊都在關中斷時動 queue，所以只會有一個人成功把它拿下來，不會被叫醒兩次。", "s-sm")
    return figure(f, "一個 task 只能睡在一條 queue 上，但可以有兩種醒法。")


def f_absolute():
    f = Fig("f-absolute", 260, "期限寫絕對時間還是相對時間。每 0.4 秒被別人的封包吵醒一次。寫再等一秒：每次重新算，永遠等不完。寫等到第 100 個 tick：吵醒幾次都一樣，時間到就醒")
    lane(f, 12, 90, "「再等 1 秒」：每次醒來重新算")
    lane(f, 114, 90, "「等到第 100 個 tick」：吵幾次都一樣")
    for y0, abs_ in ((50, 0), (152, 1)):
        f.raw(f'<line x1="40" y1="{y0 + 24}" x2="860" y2="{y0 + 24}" stroke="var(--muted)" stroke-width="2"/>')
        for i in range(2 if abs_ else 6):
            x = 40 + (i + 1) * 120
            f.box(x - 5, y0 + 14, 10, 20, role="dev", rx=2)
        if abs_:
            f.labeled(330, y0 + 4, 140, 38, "時間到，-110", role="bios")
            f.text(490, y0 + 12, "吵醒兩次，還是第 1 秒整結束", "s-sm")
        else:
            f.text(776, y0 + 14, "還在等…", "s-lbl")
    f.text(20, 236, "綠色是被叫醒、但不是我要的答案。ARP 表共用一條 queue，別人的答案來了大家都會醒，所以這種事一定會發生。", "s-sm")
    return figure(f, "所以函式叫 sleep_on_until，收的是一個時刻。")


def f_wrap():
    f = Fig("f-wrap", 230, "tick 是 32 位元，會繞回 0。期限在繞回之後，now 還沒繞回：直接比大小會以為時間早就過了；相減再看正負則得到負 80，還沒到")
    f.raw('<line x1="60" y1="70" x2="840" y2="70" stroke="var(--muted)" stroke-width="2"/>')
    f.raw('<line x1="450" y1="36" x2="450" y2="104" stroke="var(--amber)" stroke-width="2" stroke-dasharray="6 4"/>')
    f.ctext(450, 28, "繞回 0", "s-key")
    f.labeled(200, 48, 170, 44, "now = 0xffffffd0", role="c", title_cls="s-key")
    f.labeled(560, 48, 170, 44, "期限 = 0x00000020", role="bios", title_cls="s-key")
    f.text(60, 140, "now >= 期限", "s-key")
    f.text(260, 140, "成立：以為時間早就到了，一秒都不等", "s-lbl")
    f.text(60, 170, "(int32_t)(now - 期限) >= 0", "s-key")
    f.text(340, 170, "0xffffffb0，也就是 -80：還有 80 個 tick，不成立", "s-lbl")
    f.text(20, 210, "100 Hz 的話，497 天才繞一次。這種 bug 平常測不到，等它發生時機器已經開了一年多。", "s-sm")
    return figure(f, "只比「差多少」，不比「誰大」。")


def f_race():
    f = Fig("f-race", 330, "問完到睡著之間。關著中斷：詢問送出、回覆馬上到，中斷等在外面，等 task 睡好、中斷打開才進來，叫醒它，0 毫秒。中間開了一下中斷：netd 搶先處理回覆、叫醒，那時沒有人在睡，task 才去睡，一秒後才再問")
    def tl(y, name, items):
        lane(f, y, 134, name)
        for x, w, dy, t, s, r in items:
            f.labeled(x, y + 28 + dy, w, 44, t, sub=s, role=r)
    tl(12, "中斷一直關著：0 ms", [(30, 120, 0, "問", "推 tail", "c"), (156, 150, 0, "睡著", "掛上 queue", "c"), (330, 230, 50, "netd：記下、叫醒", "這時候中斷才進得來", "dev"), (580, 200, 0, "醒來，有答案", None, "c")])
    f.text(170, 118, "回覆早就到了，等在外面", "s-sm")
    tl(158, "問完開了一下中斷：1000 ms", [(30, 120, 0, "問", "推 tail", "c"), (160, 230, 50, "netd：記下、叫醒", "沒有人在睡", "bios"), (400, 130, 0, "睡著", "錯過了", "c"), (540, 330, 0, "一秒後時間到，才看到答案", "一直都在表裡", "bios")])
    f.text(20, 316, "Step 25 的 lost wakeup，換了一個地方。真的網路要幾百微秒才有回覆，QEMU 是零：它把這個 bug 放到最大。", "s-sm")
    return figure(f, "先掛上去，才放人進來。")


def f_self():
    f = Fig("f-self", 250, "netd 自己呼叫 arp_resolve。它睡著等回答，回答到了網卡的環裡，但從環裡拿封包的就是 netd。它在等自己")
    f.labeled(60, 60, 250, 70, "netd", sub="睡在 arp_resolve 裡", role="c", title_cls="s-key")
    f.labeled(590, 60, 250, 70, "接收環", sub="回答已經躺在裡面", role="asm")
    f.path("M310,80 L588,80")
    f.ctext(450, 70, "等回答被記進表裡", "s-lbl")
    f.path("M590,112 L312,112")
    f.ctext(450, 134, "等 netd 來拿", "s-lbl")
    f.text(20, 184, "線上兩次都是問完馬上就有回答，kernel 卻說沒有人回答。", "s-sm")
    f.text(20, 208, "規則：netd 走得到的地方，一律不准呼叫會等封包的函式。", "s-sm")
    f.text(20, 232, "下一步 netd 要回 ping，就會碰到：它只能用表裡已經有的答案，沒有就先放棄。", "s-sm")
    return figure(f, "一個人的 deadlock。")


def f_filter():
    f = Fig("f-filter", 350, "一個封包要通過幾關。夠不夠 14 bytes、是不是給我或廣播、類型認不認得、ARP 的固定欄位對不對，每一關失敗都有自己的計數器")
    rows = [("夠 14 bytes 嗎", "too_short", "1"), ("給我的，或給所有人的嗎", "not_ours", "1"), ("類型是 0806 嗎", "unknown_type", "1"), ("ARP：夠 28 bytes、長度是 6 和 4、是問或答、對方的位址合理", "bad_arp", "5")]
    for i, (q, c, n) in enumerate(rows):
        y = 20 + i * 62
        f.labeled(30, y, 520, 44, q, role="c")
        f.line(550, y + 22, 648, y + 22)
        f.text(566, y + 14, "不是", "s-sm")
        f.labeled(650, y, 230, 44, f"{c}（測試塞了 {n} 個）", role="bios")
        f.line(290, y + 44, 290, y + 60)
    f.labeled(30, 268, 520, 44, "是在問我們，或是我們正在等的回答，才動表", role="asm")
    f.text(20, 338, "長度用網卡說的，不用封包自己寫的。計數器分開，出事的時候才知道是哪一種。", "s-sm")
    return figure(f, "線上來的東西，先當成亂寫的。")


def f_spoof():
    f = Fig("f-spoof", 270, "沒問過就來的回答。壞人寄一個 10.0.2.2 是我。收下的話，之後給閘道的封包全部送到壞人那裡；只收正在問的，這個封包就沒有作用")
    lane(f, 12, 92, "誰的回答都收")
    f.labeled(30, 42, 260, 48, "「10.0.2.2 是我」", role="bios")
    f.line(290, 66, 348, 66)
    f.labeled(350, 42, 200, 48, "表被改掉", role="asm")
    f.line(550, 66, 608, 66)
    f.labeled(610, 42, 260, 48, "往外的封包都先經過壞人", role="bios")
    lane(f, 118, 92, "只收正在問的")
    f.labeled(30, 148, 260, 48, "「10.0.2.2 是我」", role="bios")
    f.line(290, 172, 348, 172)
    f.labeled(350, 148, 200, 48, "這一格不是 ASKING", role="asm")
    f.line(550, 172, 608, 172)
    f.labeled(610, 148, 260, 48, "當作沒看到", role="c")
    f.text(20, 236, "擋不住全部：剛好在我們問的時候搶先回答、或假裝成別人來問我們，照樣騙得過。ARP 沒有簽名，", "s-sm")
    f.text(20, 256, "kernel 能做的只是把門縫關小；真的要防，靠交換器檢查，或上層自己加密驗證（HTTPS）。", "s-sm")
    return figure(f, "ARP spoofing：協定本身就相信每一個人。")


FIGS = [f_ask, f_path, f_frame, f_order, f_packed, f_states, f_two, f_lost, f_deadline, f_absolute, f_wrap, f_race, f_self, f_filter, f_spoof]

if __name__ == "__main__":
    figs = {fn.__name__.replace("_", "-"): fn() for fn in FIGS}
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
