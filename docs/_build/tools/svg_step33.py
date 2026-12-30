#!/usr/bin/env python3
"""寫作用：產生 Step 33 章裡的機制圖，寫進 docs/_build/src/step33.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step33.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step33.py f-ports    # 只印一張

這一章的顏色：紫（c）= kernel，藍綠（asm）= 封包裡的資料，綠（dev）= 名稱伺服器與線上，橘（bios）= 出錯、時間；沒有顏色 = ring 3 的程式。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step33.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_who():
    f = Fig("f-who", 300, "host alias.test 的全程。HOST.ELF 裡的 resolve 組出問題，經過 socket 與 UDP 送到 10.0.2.2 的 port 10053，QEMU 轉給主機上的假 DNS；回答照原路回來")
    f.labeled(20, 30, 210, 60, "HOST.ELF", sub="host alias.test", title_cls="s-key")
    f.line(125, 90, 125, 118)
    f.labeled(20, 120, 210, 60, "resolve（dns.c）", sub="組問題、等、重送、解讀", title_cls="s-key")
    f.line(230, 142, 288, 142)
    f.line(290, 160, 232, 160)
    f.labeled(290, 120, 170, 60, "kernel", sub="UDP、IP、Ethernet", role="c")
    f.line(460, 142, 518, 142)
    f.line(520, 160, 462, 160)
    f.labeled(520, 120, 170, 60, "QEMU 的網路", sub="10.0.2.2 就是主機", role="dev")
    f.line(690, 142, 728, 142)
    f.line(730, 160, 692, 160)
    f.labeled(730, 120, 150, 60, "dns-stub.py", sub="127.0.0.1:10053", role="dev", title_cls="s-key")
    f.raw('<line x1="260" y1="20" x2="260" y2="210" stroke="var(--amber)" stroke-width="1.5" stroke-dasharray="6 4"/>')
    f.text(196, 206, "ring 3", "s-sm")
    f.text(270, 206, "kernel", "s-sm")
    f.text(20, 244, "kernel 不知道什麼是 DNS，它只是把 bytes 送到某台機器的某個 port。名字是 ring 3 自己的事，", "s-sm")
    f.text(20, 264, "改 DNS 的寫法不用動 kernel，解析壞掉也只壞一個程式。", "s-sm")
    f.text(20, 288, "沒有 DNS.TXT 的時候，問的是 10.0.2.3 的 port 53：QEMU 會轉給主機真正的 DNS。", "s-sm")
    return figure(f, "這一章的圖：沒有顏色是 ring 3 的程式、紫色是 kernel、藍綠是封包、綠色是外面、橘色是出錯與時間。")


def f_udphdr():
    f = Fig("f-udphdr", 230, "UDP 標頭 8 bytes：來源 port 49164、目的 port 10053、長度 36、檢查和 7ee8。後面 28 bytes 是 DNS 的問題")
    x = 20
    for w, a, b, r in ((150, "49164", "我的 port", "c"), (150, "10053", "對方的 port", "dev"), (130, "36", "標頭＋內容", "asm"), (130, "7ee8", "檢查和", "bios"), (300, "DNS 的問題", "28 bytes", None)):
        f.labeled(x, 40, w - 4, 60, a, sub=b, role=r, dashed=r is None, title_cls="s-mono" if a[0] != "D" else "s-lbl")
        x += w
    f.text(20, 28, "UDP 標頭：四個 16 位元的數字，沒有別的", "s-head")
    f.text(20, 140, "沒有序號、沒有「我收到了」、沒有連線的開始與結束。UDP 比 IP 只多了一件事：交給哪一個程式。", "s-sm")
    f.text(20, 162, "寄的人要的東西都得自己做：掉了要不要重送、順序亂了怎麼辦、對方忙不過來怎麼辦。", "s-sm")
    f.text(20, 184, "TCP 就是把這些全部做好的那一個，所以它比這整個階段加起來還大。", "s-sm")
    return figure(f, "這是 host alias.test 真正送出去的 8 bytes。")


def f_ports():
    f = Fig("f-ports", 280, "port 把封包分給程式。三個行程同時在等，各有自己的本機 port。回答的目的 port 是 49165，就交給第二個 socket")
    f.labeled(20, 110, 200, 60, "封包到了 10.0.2.15", sub="目的 port 49165", role="asm")
    f.line(220, 140, 288, 140)
    f.labeled(290, 100, 170, 80, "sock_deliver", sub="種類、port、對方", role="c", title_cls="s-key")
    for i, (p, n, hit) in enumerate((("49164", "host slow2.test", 0), ("49165", "host other.test", 1), ("49166", "host plain.test", 0))):
        y = 30 + i * 76
        f.labeled(560, y, 130, 54, p, sub="socket", role="asm" if hit else None, dashed=not hit, title_cls="s-key")
        f.labeled(710, y, 170, 54, n, role=None)
        f.line(460, 140, 558, y + 27, dashed=not hit)
    f.text(20, 262, "本機的 port 由 kernel 從 49152 起輪流配。IP 位址是「哪一台」，port 是「這一台的哪一個程式」。", "s-sm")
    return figure(f, "同一台機器、同一張網卡、三個程式。")


def f_match():
    f = Fig("f-match", 260, "收下的條件：本機 port、對方的位址、對方的 port 都要對。其他人知道我的 port，寄東西來也收不到")
    f.labeled(330, 90, 230, 70, "socket：49165", sub="只跟 10.0.2.2:10053 說話", role="c")
    for y, a, b, ok in ((20, "10.0.2.2:10053", "位址、port 都對", 1), (95, "10.0.2.2:54", "port 不對", 0), (170, "10.0.2.9:10053", "位址不對", 0)):
        f.labeled(20, y, 200, 56, a, sub=b, role="dev" if ok else "bios", title_cls="s-key")
        f.line(220, y + 28, 328, 125 + (y - 95) // 6, dashed=not ok)
    f.line(560, 125, 638, 125)
    f.labeled(640, 97, 230, 56, "只有第一個進佇列", sub="其他兩個 nobody 加一", role="asm")
    f.text(20, 248, "connect 沒有送出任何封包，只是在 kernel 裡記下「我只跟這個人講話」。", "s-sm")
    return figure(f, "UDP 沒有連線，但可以有對象。")


def f_pseudo():
    f = Fig("f-pseudo", 270, "UDP 的檢查和多算 12 bytes 的假標頭：來源 IP、目的 IP、0、協定 17、UDP 長度。這段不送出去，兩邊各自從 IP 標頭拼出來")
    f.text(20, 26, "只拿來算，不送出去", "s-head")
    x = 20
    for w, a, b in ((180, "10.0.2.15", "來源 IP"), (180, "10.0.2.2", "目的 IP"), (60, "0", ""), (60, "17", ""), (90, "36", "長度")):
        f.labeled(x, 38, w - 4, 54, a, sub=b or None, role="bios", dashed=True)
        x += w
    f.text(20, 126, "真的在線上", "s-head")
    f.labeled(20, 138, 236, 54, "UDP 標頭", sub="8 bytes", role="asm")
    f.labeled(260, 138, 326, 54, "內容", sub="28 bytes", role="asm")
    f.path("M596,38 L612,38 L612,192 L596,192", arrow=False)
    f.line(612, 115, 658, 115)
    f.labeled(660, 88, 210, 54, "檢查和", sub="全部一起加", role="c")
    f.text(20, 226, "為什麼要加 IP 位址：封包萬一送錯機器，內容一個 bit 都沒壞，UDP 自己看不出來；", "s-sm")
    f.text(20, 246, "把位址算進去，收的人用自己的位址去驗，就對不起來。", "s-sm")
    return figure(f, "檢查的不只是「有沒有壞」，還有「是不是給我的」。")


def f_zero():
    f = Fig("f-zero", 220, "檢查和 0 的特別意思。算出來是 0，直接送 0，對方會以為沒有算、不檢查；改送 ffff，在這種加法裡 ffff 和 0 是同一個數，照樣驗得過")
    lane(f, 12, 70, "算出來是 0，就送 0")
    f.labeled(330, 24, 160, 46, "0000", role="bios", title_cls="s-key")
    f.line(490, 47, 548, 47)
    f.labeled(550, 24, 320, 46, "「他沒有算」：壞了也照收", role="bios")
    lane(f, 96, 70, "算出來是 0，改送 ffff")
    f.labeled(330, 108, 160, 46, "ffff", role="asm", title_cls="s-key")
    f.line(490, 131, 548, 131)
    f.labeled(550, 108, 320, 46, "照常檢查，加起來一樣是全 1", role="dev")
    f.text(20, 192, "平均 65536 個封包才碰到一次。測試不等運氣：先算出缺多少，再把那個數字當內容送。", "s-sm")
    f.text(20, 212, "這種加法裡，加上 ffff 等於加上 0：進位的 1 會繞回最低位。", "s-sm")
    return figure(f, "一個欄位、兩種意思，就得讓出一個值。")


def f_msg():
    f = Fig("f-msg", 350, "alias.test 的回答，63 bytes。標頭 12 bytes；問題那一段照抄；第一筆答案說本名是 real.test；第二筆是 real.test 的位址")
    rows = [("0", [(12, "標頭：識別碼 cf32、是回答、1 個問題、2 筆答案", "asm")]),
            ("12", [(8, "5alias4test0", "asm"), (4, "A、IN", None)]),
            ("28", [(2, "c00c", "bios"), (4, "CNAME、60 秒、7", None), (6, "4real c012", "asm")]),
            ("47", [(2, "c028", "bios"), (4, "A、60 秒、4", None), (6, "192.0.2.20", "dev")])]
    names = ["標頭", "問題", "答案 1", "答案 2"]
    for i, ((off, cells), n) in enumerate(zip(rows, names)):
        y, x = 24 + i * 62, 150
        f.text(20, y + 24, n, "s-lbl")
        f.text(100, y + 24, off, "s-mono")
        for w, t, r in cells:
            f.labeled(x, y, w * 60 - 4, 40, t, role=r, dashed=r is None, title_cls="s-key" if r == "bios" else "s-lbl")
            x += w * 60
    f.path("M185,148 L185,134 L200,134 L200,128")
    f.text(216, 140, "c00c：名字在位移 12，就是 alias.test", "s-sm")
    f.path("M185,210 L185,196 L600,196 L600,190")
    f.text(616, 205, "c028：在位移 40，就是 real.test", "s-sm")
    f.text(20, 296, "名字不用 0 結尾的字串，用「長度＋字」一段一段寫。長度的高兩位是 11 的時候不是長度，是指標：", "s-sm")
    f.text(20, 316, "後面 14 位元說「剩下的在封包的第幾個 byte」。同一個名字出現很多次，只要寫一次。", "s-sm")
    f.text(20, 338, "real 後面接的 c012 也是指標，指到問題裡的「4test0」，連 .test 都省了。", "s-sm")
    return figure(f, "上面實跑印的那 63 bytes，拆開來看。")


def f_loop():
    f = Fig("f-loop", 240, "指標的三種壞法。指到自己，永遠跳不出來；指到封包外面；長度超過剩下的 bytes。每一步都先檢查再讀，跳的次數有上限")
    f.labeled(30, 40, 230, 54, "位移 27：c0 1b", sub="「請看位移 27」", role="bios", title_cls="s-key")
    f.path("M145,94 L145,122 L10,122 L10,67 L28,67")
    f.ctext(145, 142, "跳一輩子", "s-sm")
    f.labeled(330, 40, 230, 54, "指到 封包結尾之後", sub="讀到別人的記憶體", role="bios")
    f.ctext(445, 122, "at >= size：不讀", "s-sm")
    f.labeled(630, 40, 240, 54, "長度 63，只剩 5 個", sub="照著往後讀就出界", role="bios")
    f.ctext(750, 122, "at + n > size：不讀", "s-sm")
    f.text(20, 184, "規則只有一條：封包裡的每一個數字，在拿來用之前先跟「實際收到幾個 byte」比。", "s-sm")
    f.text(20, 208, "跳的次數另外設上限 16：每一次指標都合法，合起來還是可能繞成一圈。", "s-sm")
    f.text(20, 230, "審查時拿六百萬個亂改過的回答去餵它，沒有一次出界，也沒有卡住。", "s-sm")
    return figure(f, "解析別人給的資料，是最常出漏洞的地方。")


def f_retry():
    f = Fig("f-retry", 280, "重送。第一次沒有回答，2 秒後用同一個識別碼再問；第一次的回答晚到，照樣認得。如果重送換了識別碼，晚到的回答就被當成別人的")
    lane(f, 12, 100, "三次用同一個識別碼")
    lane(f, 126, 100, "每次換一個（實驗）")
    for y, ids, last, r in ((44, ("7ee1", "7ee1"), "認得：查到了", "dev"), (158, ("4be4", "4be5"), "4be4？不是我現在問的", "bios")):
        f.labeled(30, y, 130, 46, "問 " + ids[0], role="c")
        f.line(160, y + 23, 358, y + 23, dashed=True)
        f.ctext(260, y + 14, "2 秒，沒有回答", "s-sm")
        f.labeled(360, y, 130, 46, "問 " + ids[1], role="c")
        f.line(490, y + 23, 528, y + 23)
        f.labeled(530, y, 130, 46, "答 " + ids[0], sub="第一次的，晚到", role="asm")
        f.line(660, y + 23, 688, y + 23)
        f.labeled(690, y, 190, 46, last, role=r)
    f.text(20, 252, "慢和掉了，從這一頭看起來一模一樣。用同一個識別碼，兩種情況都處理到了：反正問的是同一件事。", "s-sm")
    f.text(20, 272, "問兩次也沒有壞處：查名字不會改變任何東西。扣款就不能這樣重送。", "s-sm")
    return figure(f, "重送的是同一個問題，不是新的問題。")


def f_cname():
    f = Fig("f-cname", 230, "找位址的迴圈。先找 alias.test 的位址，沒有，但它的本名是 real.test；改找 real.test，從頭再看一遍，找到位址 192.0.2.20")
    f.labeled(20, 60, 190, 60, "要找 alias.test", role=None)
    f.line(210, 90, 248, 90)
    f.labeled(250, 50, 190, 80, "看過每一筆", sub="主人是它、種類是 A？", role="c")
    f.line(440, 90, 478, 90)
    f.labeled(480, 60, 170, 60, "有：完成", sub="192.0.2.20", role="dev")
    f.path("M345,130 L345,170 L115,170 L115,122")
    f.text(130, 164, "只有 CNAME：改找 real.test，從頭再看", "s-sm")
    f.labeled(690, 60, 190, 60, "都沒有：沒有位址", role="bios")
    f.path("M345,50 L345,24 L785,24 L785,58")
    f.text(20, 206, "每一輪都從第一筆看起，所以 CNAME 在前在後都行。最多 8 輪：本名的本名可能又指回自己。", "s-sm")
    return figure(f, "第一筆答案不一定是答案。")


def f_dirty():
    f = Fig("f-dirty", 270, "審查找到的錯。同一個行程先問 longername.test 再問 a.test，後面四個 byte 只寫了兩個，另外兩個是上一個名字留下的字")
    def cells(y, items):
        for i, (t, r) in enumerate(items):
            f.labeled(200 + i * 56, y, 52, 40, t, role=r, title_cls="s-mono")
    f.text(20, 50, "第一次的問題", "s-sm")
    cells(28, [("e", None), ("r", None), ("n", None), ("a", None), ("m", None), ("e", None), ("4", None)])
    f.text(20, 120, "第二次，舊寫法", "s-sm")
    cells(98, [("s", "asm"), ("t", "asm"), ("0", "asm"), ("61", "bios"), ("01", "c"), ("65", "bios"), ("01", "c")])
    f.text(610, 50, "longername.test 的一部分", "s-sm")
    f.text(610, 124, "61、65 是上一次的字", "s-sm")
    f.text(20, 190, "修正之後", "s-sm")
    cells(168, [("s", "asm"), ("t", "asm"), ("0", "asm"), ("00", "c"), ("01", "c"), ("00", "c"), ("01", "c")])
    f.text(610, 194, "種類 A、類別 IN", "s-sm")
    f.text(20, 240, "高位的 byte「反正是 0」，所以沒寫。第一次真的是 0。這和上一章的檢查和是同一種錯：用到的每一格都要寫。", "s-sm")
    f.text(20, 260, "假 DNS 不看這四格，所以測試全過；現在 pcap-check 會看。", "s-sm")
    return figure(f, "靜態變數一開始是 0，只有一開始是。")


def f_layers():
    f = Fig("f-layers", 330, "階段八做完的樣子。ring 3：ping、host、dns.c；socket；UDP 與 ICMP；IP；ARP 與 Ethernet；e1000；PCI。每一層旁邊是做它的 step")
    rows = [("ping、host、dns.c", "ring 3", None, "32、33"), ("socket", "一種 fd", "c", "32"), ("UDP　｜　ICMP", "哪一個程式　｜　你在嗎", "c", "33、32"),
            ("IP", "哪一台機器", "c", "32"), ("Ethernet　｜　ARP", "這一段交給誰　｜　他的 MAC 是多少", "c", "31"), ("e1000", "兩個環、DMA、中斷", "dev", "30"), ("PCI", "網卡在哪裡", "dev", "29")]
    for i, (a, b, r, s) in enumerate(rows):
        y = 16 + i * 42
        f.labeled(150, y, 270, 36, a, role=r)
        f.text(440, y + 23, b, "s-sm")
        f.text(60, y + 23, f"Step {s}", "s-sm")
    f.text(20, 322, "每一層只跟上下兩層說話。換一張網卡，動最下面兩格；加 TCP，加在 UDP 旁邊。", "s-sm")
    return figure(f, "五個 step，從一條匯流排疊到一個名字。")


FIGS = [f_who, f_udphdr, f_ports, f_match, f_pseudo, f_zero, f_msg, f_loop, f_cname, f_retry, f_dirty, f_layers]

if __name__ == "__main__":
    figs = {fn.__name__.replace("_", "-"): fn() for fn in FIGS}
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
