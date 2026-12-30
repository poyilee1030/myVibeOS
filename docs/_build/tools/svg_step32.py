#!/usr/bin/env python3
"""寫作用：產生 Step 32 章裡的機制圖，寫進 docs/_build/src/step32.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step32.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step32.py f-nest     # 只印一張

這一章的顏色：紫（c）= kernel，藍（user）= ring 3 的程式，綠（dev）= 線上與別的機器，藍綠（asm）= 封包與資料，橘（bios）= 出錯、時間。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step32.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_nest():
    f = Fig("f-nest", 250, "一個 ping 的 98 bytes。最外面是 Ethernet 標頭 14 bytes，裡面是 IP 標頭 20 bytes，再裡面是 ICMP 標頭 8 bytes 與 56 bytes 內容")
    f.box(20, 30, 860, 150, role="dev")
    f.labeled(30, 60, 120, 100, "Ethernet", sub="14 bytes", role="dev")
    f.box(160, 50, 710, 120, role="c")
    f.labeled(170, 70, 150, 80, "IP", sub="20 bytes", role="c")
    f.box(330, 60, 530, 100, role="asm")
    f.labeled(340, 78, 140, 64, "ICMP", sub="8 bytes", role="asm")
    f.labeled(490, 78, 360, 64, "內容", sub="56 bytes，由 ping 決定", role=None, dashed=True)
    f.text(20, 210, "Ethernet 說「這一段先交給誰」，IP 說「最後要給誰」，ICMP 說「這是問還是答、第幾個」。", "s-sm")
    f.text(20, 232, "送的時候由裡往外包，收的時候由外往裡拆；每一層只看自己那一段，不管裡面裝什麼。", "s-sm")
    return figure(f, "這一章的圖：紫色是 kernel、綠色是線上與別的機器、藍綠是資料、橘色是出錯與時間。")


def f_path():
    f = Fig("f-path", 390, "ping 10.0.2.2 一次來回。程式 write，kernel 的 sock_write、icmp_send、ip_send、eth_send、e1000_send 一層一層加標頭；回來的路上 netd、ip_input、icmp_input、sock_deliver 一層一層拆，叫醒睡在 read 的程式")
    f.raw('<line x1="10" y1="92" x2="890" y2="92" stroke="var(--amber)" stroke-width="1.5" stroke-dasharray="6 4"/>')
    f.text(20, 88, "ring 3", "s-sm")
    f.text(20, 108, "kernel", "s-sm")
    f.labeled(90, 24, 230, 48, "PING.ELF：write", role=None, title_cls="s-key")
    f.labeled(580, 24, 230, 48, "PING.ELF：read 返回", role=None, title_cls="s-key")
    left = [("sock_write", "從程式抄進來"), ("icmp_send", "識別碼、檢查和"), ("ip_send", "IP 標頭、下一站"), ("eth_send", "MAC")]
    right = [("sock_deliver", "放進佇列、叫醒"), ("icmp_input", "問還是答"), ("ip_input", "檢查標頭"), ("netd", "從環裡拿")]
    for i, ((a, b), (c, d)) in enumerate(zip(left, right)):
        y = 112 + i * 58
        f.labeled(90, y, 230, 44, a, sub=b, role="c", title_cls="s-key")
        f.labeled(580, y, 230, 44, c, sub=d, role="c", title_cls="s-key")
        f.line(205, y - (40 if i == 0 else 14), 205, y - 2)
        f.line(695, y, 695, y - (38 if i == 0 else 12))
    f.path("M320,308 L578,308")
    f.labeled(370, 286, 160, 44, "網卡與線上", role="dev")
    f.text(20, 362, "左邊在 system call 裡跑，右邊在 netd 裡跑。中間那段時間，ping 睡在自己那個 socket 的佇列上。", "s-sm")
    f.text(20, 382, "下一步的 UDP 只會換掉 icmp 那一格，上面和下面都不動：這就是分層的好處。", "s-sm")
    return figure(f, "下去一層一層包，上來一層一層拆。")


def f_iphdr():
    f = Fig("f-iphdr", 330, "IP 標頭 20 bytes。版本與標頭長度 45、總長度、識別碼、分片、TTL 64、協定 1、檢查和、來源位址 10.0.2.15、目的位址 10.0.2.2")
    rows = [[(1, "4、5", "版本、標頭長", "c"), (1, "TOS", "0", None), (2, "總長度", "標頭＋內容", "asm")],
            [(2, "識別碼", "分片用", None), (2, "分片", "0：沒有切", None)],
            [(1, "TTL", "64", "bios"), (1, "協定", "1 = ICMP", "asm"), (2, "檢查和", "只算這 20 bytes", "bios")],
            [(4, "來源位址", "10.0.2.15", "c")], [(4, "目的位址", "10.0.2.2", "dev")]]
    for i, r in enumerate(rows):
        x, y = 90, 24 + i * 50
        f.text(30, y + 26, f"{i * 4}", "s-mono")
        for n, t, s, role in r:
            f.labeled(x, y, n * 160 - 4, 45, t, sub=s, role=role, dashed=role is None)
            x += n * 160
    f.ctext(770, 60, "每一列 4 bytes", "s-sm")
    f.text(20, 300, "左邊的數字是位移。標頭長度的單位是 4 bytes，所以 5 就是 20 bytes；有選項的話會更長，", "s-sm")
    f.text(20, 320, "收的時候要照它說的長度往後找內容，不能假設永遠是 20。", "s-sm")
    return figure(f, "虛線的三格我們不用，但位置要留著。")


def f_sum():
    f = Fig("f-sum", 270, "檢查和的例子。十個 16 位元的數字相加得到 2479c，超過 16 位元的 2 加回最低位得到 479e，取反得到 b861。收的人連 b861 一起加，得到 ffff")
    f.labeled(20, 40, 400, 56, "4500 + 0073 + 0000 + 4000 + 4011", sub="+ 0000 + c0a8 + 0001 + c0a8 + 00c7", role="asm", title_cls="s-mono", sub_cls="s-mono")
    f.line(420, 68, 468, 68)
    f.labeled(470, 40, 110, 56, "2479c", sub="超過 16 位", role="c", title_cls="s-key")
    f.line(580, 68, 618, 68)
    f.labeled(620, 40, 110, 56, "479e", sub="2 加回去", role="c", title_cls="s-key")
    f.line(730, 68, 768, 68)
    f.labeled(770, 40, 110, 56, "b861", sub="每一位取反", role="bios", title_cls="s-key")
    f.text(20, 28, "送的人：檢查和那一格先當 0", "s-head")
    f.text(20, 138, "收的人：連檢查和一起加", "s-head")
    f.labeled(20, 150, 400, 48, "479e + b861", role="asm", title_cls="s-mono")
    f.line(420, 174, 618, 174)
    f.labeled(620, 150, 260, 48, "ffff，取反是 0：沒有壞", role="dev")
    f.text(20, 230, "一個數加上它的反，每一位都是 1。所以收的人不用知道檢查和放在哪裡，整段加起來就對了。", "s-sm")
    f.text(20, 252, "它抓得到大部分的隨機錯誤，抓不到兩個欄位對調，也擋不了存心竄改的人：誰都能重算一次。", "s-sm")
    return figure(f, "開機測試的第一行就是這個例子。")


def f_swap():
    f = Fig("f-swap", 230, "照記憶體裡的順序加。x86 讀出來每個數字的兩個 byte 都是反的，加起來的結果也剛好是反的，再照原樣存回去，線上就是對的")
    lane(f, 12, 74, "網路的看法")
    lane(f, 100, 74, "x86 的看法：每個數字都前後對調")
    for y, a, b, r in ((28, "4500 + 0073", "4573", "ba8c"), (116, "0045 + 7300", "7345", "8cba")):
        f.labeled(290, y, 190, 44, a, role="asm", title_cls="s-mono")
        f.line(480, y + 22, 538, y + 22)
        f.labeled(540, y, 110, 44, b, role="c", title_cls="s-mono")
        f.line(650, y + 22, 708, y + 22)
        f.labeled(710, y, 160, 44, r, sub="線上：ba 8c", role="bios", title_cls="s-mono")
    f.text(20, 200, "進位加回最低位，所以高低兩半誰前誰後都一樣，結果只差一次對調，存回記憶體又對調回來。", "s-sm")
    f.text(20, 220, "所以檢查和這一格不用 htons。多換一次就錯了。", "s-sm")
    return figure(f, "唯一不用換順序的 16 位元欄位。")


def f_route():
    f = Fig("f-route", 270, "路由。目的地在 10.0.2.x，直接問它的 MAC；不在的話，問閘道 10.0.2.2 的 MAC。兩種情況 IP 標頭的目的位址都不變")
    f.labeled(20, 100, 200, 60, "要送給 dst", role="c")
    f.line(220, 130, 268, 130)
    f.labeled(270, 90, 240, 80, "dst 前 24 位是 10.0.2 嗎", sub="dst & 遮罩", role="c")
    f.path("M390,90 L390,54 L558,54")
    f.path("M390,170 L390,206 L558,206")
    f.text(400, 78, "是", "s-sm")
    f.text(400, 194, "不是", "s-sm")
    f.labeled(560, 26, 310, 56, "問 dst 的 MAC", sub="10.0.2.3 → 52:55:0a:00:02:03", role="dev")
    f.labeled(560, 178, 310, 56, "問閘道的 MAC", sub="192.0.2.1 → 52:55:0a:00:02:02", role="dev")
    f.text(20, 258, "一般電腦的路由表長得多，但最後一行幾乎都一樣：「其他的，交給閘道」。", "s-sm")
    return figure(f, "整張路由表就是一個 if。")


def f_hops():
    f = Fig("f-hops", 290, "一個封包經過兩台路由器。IP 的來源與目的從頭到尾不變；Ethernet 的來源與目的每一段都換；TTL 每過一台減一")
    for x, n, r in ((20, "我們", "c"), (250, "閘道", "dev"), (480, "路由器", "dev"), (710, "192.0.2.1", "dev")):
        f.labeled(x, 24, 150, 50, n, role=r)
    for x in (170, 400, 630):
        f.line(x, 49, x + 78, 49)
    f.text(20, 112, "每一段的標頭", "s-head")
    rows = [("MAC 給誰", ["閘道", "路由器", "目的地"], "dev"), ("IP 給誰", ["192.0.2.1"] * 3, "c"), ("TTL", ["64", "63", "62"], "bios")]
    for i, (n, vals, r) in enumerate(rows):
        y = 124 + i * 40
        f.text(20, y + 22, n, "s-sm")
        for j, v in enumerate(vals):
            f.labeled(130 + j * 230, y, 180, 34, v, role=r)
    f.text(20, 276, "一台路由器只看目的 IP、決定下一站、換掉外面那一層、TTL 減一。減到 0 就丟掉：設定錯了、繞圈的封包不會永遠活著。", "s-sm")
    return figure(f, "裡面那一層不變，外面那一層每一段都換。")


def f_echo():
    f = Fig("f-echo", 250, "ICMP echo 的 8 bytes 標頭。問：type 8；答：type 0。檢查和涵蓋標頭與內容；識別碼是哪一個 ping，序號是第幾次。答的人只改 type 與檢查和")
    for y, name, t, s in ((34, "問", "8", "6140"), (134, "答", "0", "6940")):
        f.text(20, y + 34, name, "s-head")
        x = 70
        for w, a, b, r in ((90, t, "type", "bios"), (90, "0", "code", None), (130, s, "檢查和", "bios"), (130, "000c", "識別碼：誰問的", "c"), (120, "0001", "第幾次", "c"), (240, "21 22 23 24 …", "內容，照抄", "asm")):
            f.labeled(x, y, w - 4, 56, a, sub=b, role=r, dashed=r is None, title_cls="s-mono")
            x += w
    f.path("M190,92 L190,132")
    f.path("M720,92 L720,132")
    f.path("M500,92 L500,132")
    f.text(20, 226, "這是 shell 裡第一個 ping 的一問一答，直接從 pcap 抄的。type 少了 8，檢查和的高位就多了 8。", "s-sm")
    return figure(f, "答的人不用懂內容，抄回去就好。")


def f_pad():
    f = Fig("f-pad", 240, "Ethernet 封包最短 60 bytes。47 bytes 的 ping 後面補了 13 個 0；IP 標頭的總長度寫 33，所以內容到哪裡為止只有它知道")
    x = 20
    for w, t, s, r in ((170, "Ethernet", "14", "dev"), (220, "IP（總長度 = 33）", "20", "c"), (120, "ICMP", "8", "asm"), (100, "abcde", "5", "asm"), (240, "0 0 0 0 0 0 …", "補的 13 bytes", None)):
        f.labeled(x, 40, w - 4, 56, t, sub=s, role=r, dashed=r is None)
        x += w
    f.path("M190,120 L190,112 L626,112 L626,120", arrow=False)
    f.ctext(408, 136, "33 bytes：IP 說的", "s-key")
    f.path("M190,166 L190,158 L866,158 L866,166", arrow=False)
    f.ctext(528, 182, "46 bytes：網卡說的", "s-key")
    f.text(20, 212, "檢查和抓不到這個錯：多加的全是 0，總和不變。", "s-sm")
    f.text(20, 232, "兩個長度都要看：比網卡說的還長，是說謊；比較短，就照 IP 說的。", "s-sm")
    return figure(f, "收到幾個 byte，和裡面有幾個 byte，是兩件事。")


def f_sockfd():
    f = Fig("f-sockfd", 290, "socket 是一種 fd。fd 3 指到開檔物件，種類是 FILE_SOCKET，再指到 socket：對方是誰、識別碼、期限、一串封包。fd 1 是主控台、fd 4 是檔案，走同一張表")
    f.text(30, 26, "ping 的 fd 表", "s-head")
    for i, t in enumerate(("0", "1", "2", "3")):
        f.labeled(30, 40 + i * 44, 80, 38, t, role="c" if t != "3" else "asm", title_cls="s-key")
    f.line(110, 81, 208, 81)
    f.labeled(210, 58, 170, 46, "FILE_CONSOLE", role=None, dashed=True, title_cls="s-key")
    f.line(110, 191, 208, 191)
    f.labeled(210, 166, 170, 50, "FILE_SOCKET", sub="refs = 1", role="asm", title_cls="s-key")
    f.line(380, 191, 448, 191)
    f.box(450, 130, 230, 120, role="c")
    for i, t in enumerate(("peer = 10.0.2.2", "local = 識別碼", "timeout = 1 秒", "queued = 1")):
        f.ctext(565, 156 + i * 26, t, "s-key")
    f.line(680, 191, 728, 191)
    f.labeled(730, 166, 150, 50, "封包", sub="64 bytes", role="dev")
    f.text(20, 278, "read、write、close、fork、dup2、結束時全部關掉：Step 19 到 27 寫好的都照用，只多了一種 kind。", "s-sm")
    return figure(f, "「什麼都是檔案」省下來的工。")


def f_demux():
    f = Fig("f-demux", 280, "收到回應要交給誰。同一個對方、同一個序號，兩個 socket 都在等；看識別碼才分得開。種類、識別碼、對方三個都要對")
    f.labeled(20, 50, 230, 54, "回應：id 5、seq 1", sub="內容 AAAA…", role="dev")
    f.labeled(20, 150, 230, 54, "回應：id 6、seq 1", sub="內容 BBBB…", role="dev")
    f.labeled(330, 90, 220, 80, "sock_deliver", sub="種類、識別碼、對方", role="c", title_cls="s-key")
    f.line(250, 77, 328, 115)
    f.line(250, 177, 328, 145)
    f.labeled(640, 50, 240, 54, "socket a（id 5）", sub="在等 A", role="asm")
    f.labeled(640, 150, 240, 54, "socket b（id 6）", sub="在等 B", role="asm")
    f.line(550, 115, 638, 77)
    f.line(550, 145, 638, 177)
    f.text(20, 244, "識別碼由 kernel 發，不讓程式自己填：不然寫一個別人的號碼，就能收別人的回應。", "s-sm")
    f.text(20, 266, "對方也要比：猜中識別碼、但不是我問的那台機器寄來的，不收。", "s-sm")
    return figure(f, "序號是「第幾次」，識別碼才是「誰的」。")


def f_queue():
    f = Fig("f-queue", 230, "一個 socket 的佇列最多 4 個封包。問了 6 次都沒讀，前 4 個放得下，第 5、6 個丟掉並計數。讀的時候照順序拿 1、2、3、4")
    f.labeled(20, 60, 150, 56, "netd 放進來", role="c")
    f.line(170, 88, 218, 88)
    for i in range(4):
        f.labeled(220 + i * 86, 60, 80, 56, f"seq {i + 1}", role="asm")
    f.line(564, 88, 612, 88)
    f.labeled(614, 60, 150, 56, "read 拿走一個", role=None)
    for i in range(2):
        f.labeled(220 + i * 86, 140, 80, 40, f"seq {i + 5}", role="bios", dashed=True)
    f.text(400, 165, "放不下：丟掉，queue_full 加一", "s-sm")
    f.text(20, 212, "UDP 與 ping 本來就不保證送到，所以可以丟；要保證的話，得告訴對方「慢一點」，那是 TCP 的事。", "s-sm")
    return figure(f, "不來收的人，不能把 kernel 的記憶體吃光。")


def f_loop():
    f = Fig("f-loop", 260, "ping 自己。目的地是 10.0.2.15，emit 填好標頭之後不交給網卡，直接呼叫接收的那一段；回答也一樣繞回來。全部在同一次 write 裡做完")
    f.labeled(20, 40, 170, 50, "write", sub="ping 10.0.2.15", role=None, title_cls="s-key")
    f.line(190, 65, 238, 65)
    f.labeled(240, 40, 170, 50, "emit", sub="填 IP 標頭", role="c", title_cls="s-key")
    f.line(410, 65, 478, 65)
    f.labeled(480, 40, 170, 50, "receive", sub="這是給我的", role="c", title_cls="s-key")
    f.line(650, 65, 698, 65)
    f.labeled(700, 40, 180, 50, "answer", sub="type 改成 0", role="c", title_cls="s-key")
    f.path("M790,90 L790,160 L652,160")
    f.labeled(480, 136, 170, 50, "emit → receive", sub="又是給我的", role="c", title_cls="s-key")
    f.line(480, 160, 412, 160)
    f.labeled(240, 136, 170, 50, "sock_deliver", sub="放進佇列", role="asm", title_cls="s-key")
    f.labeled(20, 136, 170, 50, "網卡", sub="完全沒碰到", role="dev", dashed=True)
    f.text(20, 220, "所以 write 還沒返回，答案已經在佇列裡。測試「只留 4 個」能數得很準，靠的就是這條路。", "s-sm")
    f.text(20, 242, "user 網路裡沒有人會主動 ping 我們；自己問自己，兩邊的程式一次都測到了。", "s-sm")
    return figure(f, "繞一圈回來，問與答都是自己。")


def f_two():
    f = Fig("f-two", 230, "兩種送法。system call 用 ip_send，表裡沒有 MAC 就睡著問；netd 用 ip_reply，表裡沒有就放棄，因為收那個 ARP 回答的就是它自己")
    lane(f, 12, 84, "ip_send：system call 用")
    f.labeled(240, 32, 170, 50, "表裡沒有 MAC", role="asm")
    f.line(410, 57, 468, 57)
    f.labeled(470, 32, 400, 50, "問，睡著等，最多三秒", sub="netd 會把回答記下來、叫醒我", role="c")
    lane(f, 108, 84, "ip_reply：netd 用")
    f.labeled(240, 128, 170, 50, "表裡沒有 MAC", role="asm")
    f.line(410, 153, 468, 153)
    f.labeled(470, 128, 400, 50, "放棄，no_mac 加一", sub="沒有別人會收封包了", role="bios")
    f.text(20, 218, "平常不會走到放棄：對方要 ping 我們之前，得先用 ARP 問我們是誰，那時就把他記下來了。", "s-sm")
    return figure(f, "上一章的規則：收的人不能等。")


def f_shell():
    f = Fig("f-shell", 230, "兩個 ping 同時跑，再打斷一個。管線裡兩個 ping 每秒各送一個，識別碼不同。之後 ping 10.0.2.2 送出兩個，按 Ctrl+C，睡著的 ping 被叫醒、結束碼 130")
    f.text(20, 26, "ping 10.0.2.2 | ping 10.0.2.3", "s-key")
    for i in range(4):
        x = 90 + i * 120
        f.labeled(x, 38, 50, 32, str(i + 1), role="asm")
        f.labeled(x + 8, 78, 50, 32, str(i + 1), role="c")
    f.text(20, 58, "→ .2", "s-mono")
    f.text(20, 98, "→ .3", "s-mono")
    f.text(620, 26, "run ping 10.0.2.2", "s-key")
    f.labeled(620, 58, 50, 32, "1", role="asm")
    f.labeled(720, 58, 50, 32, "2", role="asm")
    f.line(800, 116, 800, 92)
    f.ctext(800, 132, "Ctrl+C", "s-key")
    f.labeled(780, 58, 90, 32, "130", role="bios")
    f.text(20, 168, "兩個 ping 送的序號都是 1、2、3、4，間隔也一樣，線上完全交錯在一起；識別碼讓它們各收各的。", "s-sm")
    f.text(20, 192, "ping 大部分的時間都睡著，睡在兩次之間、或睡在 read 裡，Ctrl+C 都叫得醒。", "s-sm")
    return figure(f, "Step 27 的管線與 Step 28 的 Ctrl+C，一行都沒改就用得上。")


FIGS = [f_nest, f_path, f_iphdr, f_sum, f_swap, f_route, f_hops, f_echo, f_pad, f_sockfd, f_demux, f_queue, f_loop, f_two, f_shell]

if __name__ == "__main__":
    figs = {fn.__name__.replace("_", "-"): fn() for fn in FIGS}
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
