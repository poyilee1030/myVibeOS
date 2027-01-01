#!/usr/bin/env python3
"""寫作用：產生 Step 45 章裡的機制圖，寫進 docs/_build/src/step45.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step45.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step45.py f-rings    # 只印一張

這一章的顏色：紫（c）= 我們這一邊，綠（dev）= 對方與線上，藍綠（asm）= 環與序號，橘（bios）= 等待、出錯；沒有顏色 = ring 3 的程式。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step45.body.html"


def f_stream():
    f = Fig("f-stream", 290, "同一串 byte 切了三次：程式寫 1000、1000、1000，線上是 1000、1460、540，對方讀 3000 一次。三層的切點互不相干，byte 的順序一樣")
    f.text(20, 26, "同樣的 3000 個 byte，三層各切各的", "s-head")
    scale = 620 / 3000
    for y, name, cuts, role in ((48, "程式 write", (1000, 1000, 1000), None), (118, "線上的封包", (1000, 1460, 540), "dev"), (188, "對方 read", (3000,), "c")):
        f.text(20, y + 26, name, "s-key")
        x = 150
        for n in cuts:
            f.labeled(x, y, n * scale - 4, 42, str(n), role=role)
            x += n * scale
    f.text(20, 258, "第一次寫的時候沒有東西在路上，所以馬上送。後面兩次寫進來時對方的視窗滿了，等它打開，就合成一個滿的與一個尾巴。", "s-sm")
    f.text(20, 278, "切在哪裡每次都可能不一樣。不會變的只有：第幾個 byte 是什麼。", "s-sm")
    return figure(f, "TCP 只保證 byte 的順序，不保證你寫幾次、對方就讀幾次。")


def ruler(f, y, parts, ticks):
    """一條由左到右的序號尺。parts：(寬, 字, 顏色, 虛線)；ticks：每一段左邊（與最後右邊）的名字"""
    x = 40
    for i, (w, label, role, dashed) in enumerate(parts):
        f.labeled(x, y, w, 46, label, role=role, dashed=dashed)
        if ticks[i]:
            f.line(x, y + 76, x, y + 50)
            f.ctext(x, y + 92, ticks[i], "s-mono")
        x += w
    if ticks[len(parts)]:
        f.line(x, y + 76, x, y + 50)
        f.ctext(x, y + 92, ticks[len(parts)], "s-mono")


def f_rings():
    f = Fig("f-rings", 340, "傳送環：snd_una 到 snd_nxt 是送出去還沒確認的，snd_nxt 到 snd_end 是還沒送的。接收環：rcv_read 到 rcv_nxt 是收到還沒讀的，rcv_nxt 到 rcv_told 是說過放得下的")
    f.text(20, 26, "傳送環：程式從右邊放，對方確認了才從左邊空出來", "s-head")
    ruler(f, 44, [(150, "確認過，不要了", None, True), (230, "送出去了，還沒有回音", "bios", False), (210, "程式寫了，還沒送", "asm", False), (230, "空的", None, True)],
          [None, "snd_una", "snd_nxt", "snd_end", None])
    f.text(20, 176, "接收環：netd 從右邊放，程式從左邊讀走", "s-head")
    ruler(f, 194, [(150, "讀過了", None, True), (230, "收到了，還沒讀", "asm", False), (300, "說過放得下：對方可以送到這裡", "dev", False), (140, "還不能送", None, True)],
          [None, "rcv_read", "rcv_nxt", "rcv_told", None])
    f.text(20, 314, "每一條線都是一個序號，只會往右走。環裡的位置是「序號除以 8192 的餘數」，所以不用另外記。", "s-sm")
    f.text(20, 332, "橘色那一段送出去了還留著：要是掉在路上，只有這裡還有一份。", "s-sm")
    return figure(f, "六個序號，就是一條連線的資料的全部狀態。")


def f_pick():
    f = Fig("f-pick", 250, "一次送多少：還沒送的、對方還放得下的、一個封包裝得下的，三個取最小。放得下的比想送的少，而且路上還有東西，就先不送")
    f.text(20, 26, "一個封包裝多少？三個取最小", "s-head")
    for i, (t, sub, v) in enumerate((("還沒送的", "snd_end − snd_nxt", 5000), ("對方還放得下的", "視窗 − 路上的", 3000), ("一個封包裝得下的", "對方說的 MSS", 1460))):
        y = 44 + i * 46
        f.text(20, y + 16, t, "s-key")
        f.text(20, y + 32, sub, "s-mono")
        f.labeled(220, y, v * 0.12, 36, str(v), role=("asm", "dev", "c")[i])
    f.line(396, 40, 396, 184, arrow=False, dashed=True)
    f.text(20, 212, "這裡是 1460。送完再算一次：還沒送的剩 3540、放得下的剩 1540，又是 1460。第三次放得下的只剩 80。", "s-sm")
    f.text(20, 232, "80 個 byte 也能送，可是標頭就要 54 個。路上還有兩個封包，等它們的回音，下一次就有更大的空位。", "s-sm")
    return figure(f, "送多少由三個人決定：自己、對方、線。")


def f_edge():
    f = Fig("f-edge", 300, "視窗的右邊界。收到 1440 個 byte，還沒讀，確認往右、視窗變小，右邊界不動；讀走之後右邊界才往右")
    f.text(20, 26, "視窗其實是一條界線：「到第幾號之前都可以送」", "s-head")
    x0, s = 220, 0.062
    for i, (name, ack, win, note) in enumerate((("剛連上", 0, 8192, None), ("收了一個", 1440, 6752, None), ("收了五個", 7200, 992, None), ("程式讀了 4096", 7200, 992 + 4096, None))):
        y = 48 + i * 50
        f.text(20, y + 22, name, "s-key")
        if ack:
            f.labeled(x0, y, ack * s, 34, "收到了", role="asm")
        f.labeled(x0 + ack * s, y, win * s, 34, f"{win}" if win > 1500 else "", role="dev")
        if win < 1500:
            f.text(x0 + (ack + win) * s + 8, y + 22, str(win), "s-key")
    f.line(x0 + 8192 * s, 40, x0 + 8192 * s, 240, arrow=False, dashed=True)
    f.text(20, 268, "前三列的右邊都停在同一個地方，因為程式還沒讀。說出去的界線不能往左收：對方可能已經照它送了。", "s-sm")
    f.text(20, 288, "標頭裡寫的是長度，不是界線。對方把「確認到第幾號」加上「視窗」，就是那條線。", "s-sm")
    return figure(f, "收到資料，線不動；讀走資料，線才往右。")


def f_silly():
    f = Fig("f-silly", 236, "程式一次讀 100 個 byte。每讀一次就說一次，對方每次送 100 個，標頭佔掉三分之一；等空出一半再說，對方送的是滿的封包")
    f.text(20, 26, "環滿了，程式一次只讀 100 個 byte", "s-head")
    f.text(20, 62, "每讀一次就說", "s-key")
    for i in range(8):
        f.box(190 + i * 82, 42, 28, 32, role="bios")
        f.box(218 + i * 82, 42, 46, 32, role="dev")
    f.text(190, 96, "每個封包：標頭 54（橘）、資料 100（綠）", "s-sm")
    f.text(20, 142, "空出一半才說", "s-key")
    for i in range(2):
        f.box(190 + i * 330, 122, 12, 32, role="bios")
        f.labeled(202 + i * 330, 122, 300, 32, "1440", role="dev")
    f.text(190, 176, "一樣的標頭，載十四倍的資料", "s-sm")
    f.text(20, 212, "一旦變小就回不去了：對方填 100，我們讀 100、又說 100。所以兩邊都要忍住，收的人不說小的空位，送的人不填小的空位。", "s-sm")
    return figure(f, "只空出一點點的時候，先不要講。")


def f_overlap():
    f = Fig("f-overlap", 300, "收到的資料和已經收過的比，有四種：剛好接上，收；前半收過了，只收後半；全部收過了，不收；中間有洞，不收。四種都回 ACK")
    x = 430
    f.text(20, 26, "一段資料到了，跟「下一個要收的」比", "s-head")
    f.line(x, 42, x, 248, arrow=False, dashed=True)
    f.ctext(x, 264, "rcv_nxt", "s-mono")
    rows = (("剛好接上", ((0, 200, "asm", "收"),), "收"),
            ("前面收過了", ((-120, 120, None, "丟"), (0, 130, "asm", "收")), "只收後面那一截"),
            ("全部收過了", ((-220, 170, None, "丟"),), "一個都不收"),
            ("中間有洞", ((90, 160, None, "丟"),), "不收，等前面的"))
    for i, (name, segs, what) in enumerate(rows):
        y = 48 + i * 50
        f.text(20, y + 22, name, "s-key")
        for dx, w, role, t in segs:
            f.labeled(x + dx, y, w, 34, t, role=role, dashed=role is None)
        f.text(710, y + 22, what, "s-lbl")
    f.text(20, 290, "四種都要回：我在等第幾號。全部收過的那種最容易忘，可是對方會再送一次，正是因為上次的回音沒有到。", "s-sm")
    return figure(f, "序號一減，就知道前面有幾個收過了。")


def f_page():
    f = Fig("f-page", 270, "先算好有 10 個，再準備頁；睡著的時候另一個行程讀走 6 個；醒來照 10 個抄，就抄到還沒收的。對的順序是先準備頁，再看有幾個")
    f.text(20, 26, "兩個行程讀同一個 fd；準備頁的時候可能會睡", "s-head")
    for y, title, steps in ((48, "錯的", (("看：有 10 個", None), ("準備頁…睡著", "bios"), ("別人讀走 6 個", "asm"), ("照 10 個抄", "bios"))),
                            (138, "對的", (("準備頁…睡著", "bios"), ("別人讀走 6 個", "asm"), ("看：剩 4 個", "c"), ("抄 4 個", "c")))):
        f.text(20, y + 28, title, "s-key")
        for i, (t, role) in enumerate(steps):
            f.labeled(90 + i * 200, y, 170, 46, t, role=role)
            if i < 3:
                f.line(90 + i * 200 + 172, y + 23, 90 + (i + 1) * 200 - 2, y + 23)
    f.text(90, 118, "最後 6 個是環裡的舊東西，而且 rcv_read 會超過 rcv_nxt。", "s-sm")
    f.text(90, 208, "看完到抄完之間不會睡，所以看到的就是抄到的。", "s-sm")
    f.text(20, 246, "Step 35 的 pipe 也是這個順序。睡過之後，之前看到的都要當作過期了。", "s-sm")
    return figure(f, "會睡的事先做完，再看環。")


def f_unread():
    f = Fig("f-unread", 250, "close 的時候接收環還有沒讀的資料，送 RST；都讀完了，把傳送環的送完再送 FIN")
    f.labeled(20, 100, 150, 46, "close", role=None)
    f.line(170, 123, 238, 62)
    f.line(170, 123, 238, 188)
    f.labeled(240, 38, 220, 48, "還有沒讀的", sub="你送的我沒看完", role="bios")
    f.labeled(240, 164, 220, 48, "都讀完了", sub="好好說再見", role="c")
    f.line(460, 62, 518, 62)
    f.line(460, 188, 518, 188)
    f.labeled(520, 38, 350, 48, "RST，當場結束", sub="對方的 read、write 會知道出事了", role="bios")
    f.labeled(520, 164, 350, 48, "先送完傳送環，再送 FIN", sub="程式可以已經不在了，netd 會送完", role="c")
    f.text(20, 240, "送 FIN 的意思是「我說完了，你說的我都收到了」。沒有讀完卻送 FIN，就是說謊。", "s-sm")
    return figure(f, "對方送來的最後幾個 byte 沒有人讀，它應該要知道。")


ALL = {"f-stream": f_stream, "f-rings": f_rings, "f-pick": f_pick, "f-edge": f_edge, "f-silly": f_silly, "f-overlap": f_overlap,
       "f-page": f_page, "f-unread": f_unread}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
