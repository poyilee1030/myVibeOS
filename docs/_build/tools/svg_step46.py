#!/usr/bin/env python3
"""寫作用：產生 Step 46 章裡的機制圖，寫進 docs/_build/src/step46.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step46.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step46.py f-wire     # 只印一張

這一章的顏色：紫（c）= 我們這一邊，綠（dev）= 對方與線上，藍綠（asm）= 環與序號，橘（bios）= 掉了、等待；沒有顏色 = ring 3 的程式。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step46.body.html"


def f_wire():
    f = Fig("f-wire", 210, "網卡接到一個 QEMU socket，封包變成 UDP 交給 bad-wire.py，它丟掉、重複或晚點送，再交給另一個 socket，經過 hub 到 user 網路")
    f.text(20, 26, "每個 Ethernet 封包變成一個 UDP 封包，中間的程式就可以動手腳", "s-head")
    for i, (w, t, sub, role) in enumerate(((130, "e1000", "我們的網卡", "c"), (120, "socket", "QEMU", None), (190, "bad-wire.py", "丟、重複、晚送", "bios"), (120, "socket", "QEMU", None), (150, "user 網路", "一份完整的 TCP", "dev"))):
        x = (20, 180, 335, 560, 715)[i]
        f.labeled(x, 60, w, 56, t, sub=sub, role=role, title_cls="s-key")
        if i < 4:
            f.line(x + w + 2, 88, (180, 335, 560, 715)[i] - 2, 88)
    f.text(20, 152, "兩邊的 TCP 都不知道中間有人。一個 port 一種壞法：10090 丟掉第一個 SYN，10097 丟掉我們的第三段，10100 什麼都亂來。", "s-sm")
    f.text(20, 174, "亂數的種子固定，所以壞在哪裡大致重現得出來。時間還是會飄，不會每次一模一樣。", "s-sm")
    f.text(20, 196, "ARP、ping、UDP 原樣通過。", "s-sm")
    return figure(f, "QEMU 的網路從不掉封包，所以自己做一條會掉的。")


def f_rto():
    f = Fig("f-rto", 200, "同一段資料在第 0、1、3、7、15、31 秒各送一次，第 63 秒放棄")
    f.text(20, 26, "線斷了之後，同一段資料送出去的時刻", "s-head")
    x0, s = 40, 12.6
    f.line(x0, 84, x0 + 65 * s, 84)
    for t in (0, 1, 3, 7, 15, 31):
        f.box(x0 + t * s - 4, 62, 8, 22, role="c", rx=2)
        f.ctext(x0 + t * s, 104, t, "s-mono")
    f.box(x0 + 63 * s - 4, 62, 8, 22, role="bios", rx=2)
    f.ctext(x0 + 63 * s, 104, "63", "s-mono")
    f.ctext(x0 + 63 * s - 6, 54, "放棄", "s-key")
    for a, b in ((3, 7), (7, 15), (15, 31), (31, 63)):
        f.ctext(x0 + (a + b) / 2 * s, 78, f"{b - a} 秒", "s-sm")
    f.text(20, 142, "每次都等兩倍久。真的是路上塞車的話，大家一直用同樣的速度重送，只會更塞。", "s-sm")
    f.text(20, 164, "中間只要有一次回音，次數就從頭算。", "s-sm")
    f.text(20, 186, "還沒連上的 SYN 只送四次，15 秒就放棄，因為通常有人坐在螢幕前面等。", "s-sm")
    return figure(f, "沒有人會說「掉了」，只能自己決定等到什麼時候。")


def f_karn():
    f = Fig("f-karn", 250, "送一次，逾時，又送一次，然後回音來了。不知道是回答第一次還是第二次：從第一次算是 1.2 秒，從第二次算是 0.2 秒")
    f.text(20, 26, "重送過的，不知道回音是回答哪一次", "s-head")
    for x, t in ((230, "我們"), (640, "對方")):
        f.ctext(x, 54, t, "s-key")
        f.raw(f'<line class="axis" x1="{x}" y1="62" x2="{x}" y2="212"/>')
    f.line(234, 76, 636, 92)
    f.line(234, 156, 636, 172)
    f.line(636, 178, 234, 200)
    f.text(218, 80, "第一次", "s-sm", anchor="end")
    f.text(218, 160, "1 秒後再送", "s-sm", anchor="end")
    f.text(218, 204, "回音", "s-sm", anchor="end")
    f.text(660, 100, "是這個很慢才到？", "s-sm")
    f.text(660, 180, "還是這個很快就到？", "s-sm")
    f.text(20, 238, "猜錯了，量出來的時間就越來越離譜。所以只量沒有重送過的；等久了的那個時間先留著，量到新的才改。", "s-sm")
    return figure(f, "分不出來的就不量。")


def f_back():
    f = Fig("f-back", 250, "傳送環的三個序號。逾時的時候 snd_nxt 退回 snd_una，snd_max 留在原地；對方其實有後面的，確認一下子跳過去，snd_nxt 就跟著跳")
    f.text(20, 26, "逾時：從對方確認到的地方再送一次", "s-head")
    for y, name, nxt, parts in ((44, "逾時之前", 3, "asm"), (110, "逾時", 0, "asm"), (176, "回音來了", 3, "asm")):
        f.text(20, y + 24, name, "s-key")
        for i in range(4):
            gone = name == "回音來了" and i < 3
            f.labeled(140 + i * 150, y, 146, 36, ("第一段（掉了）", "第二段", "第三段", "還沒送")[i], role=None if gone or i == 3 else ("bios" if i == 0 else parts), dashed=gone or i == 3)
        f.line(140 + nxt * 150, y + 54, 140 + nxt * 150, y + 39)
        f.text(146 + nxt * 150, y + 54, "snd_nxt", "s-mono")
    f.text(600, 164, "snd_max 還在這裡", "s-mono")
    f.text(20, 244, "補上第一段之後，對方一次確認到第三段的結尾，因為後面兩段他早就有了。不用再送。", "s-sm")
    return figure(f, "退回去的是「下一個要送的」，不是「送到過哪裡」。")


def f_later():
    f = Fig("f-later", 230, "接收環：已經接上的、中間一個洞、後面先到的一段。洞補上之後，rcv_nxt 一次跳到那一段的結尾")
    for y, name, hole in ((40, "第二段掉了", 1), (126, "第二段到了", 0)):
        f.text(20, y + 26, name, "s-key")
        f.labeled(150, y, 150, 40, "第一段", role="asm")
        f.labeled(300, y, 150, 40, "洞" if hole else "第二段", role=None if hole else "asm", dashed=bool(hole))
        f.labeled(450, y, 300, 40, "第三、四段" + ("：先放在這裡" if hole else ""), role="bios" if hole else "asm")
        x = 300 if hole else 750
        f.line(x, y + 62, x, y + 43)
        f.text(x + 6, y + 62, "rcv_nxt", "s-mono")
    f.text(20, 20, "環的位置由序號決定，所以先到的直接放在它該在的地方", "s-head")
    f.text(20, 218, "只要另外記「從第幾號到第幾號先到了」。碰在一起的併成一段，最多記四段，記不下的就丟，反正對方會再送。", "s-sm")
    return figure(f, "不用另外準備放的地方，只要記得哪裡有東西。")


def f_dups():
    f = Fig("f-dups", 360, "第三段掉了。第四、五、六段到了，對方每次都回答我還在等第三段。第三個一樣的 ACK 一到，就只補第三段，對方一次確認到最後")
    for x, t in ((260, "我們"), (620, "對方")):
        f.ctext(x, 24, t, "s-key")
        f.raw(f'<line class="axis" x1="{x}" y1="32" x2="{x}" y2="312"/>')
    rows = ((1, "第三段", "lost"), (1, "第四段", 0), (0, "在等第三段", "第一個一樣的"), (1, "第五段", 0), (0, "在等第三段", "第二個"), (1, "第六段", 0), (0, "在等第三段", "第三個：掉了，補"), (1, "第三段", 0), (0, "到第六段都有了", 0))
    y = 48
    for mine, t, note in rows:
        if note == "lost":
            f.line(264, y, 420, y + 6, dashed=True)
            f.text(430, y + 10, "掉了", "s-key")
            f.ctext(340, y - 4, t, "s-mono")
        elif mine:
            f.line(264, y, 616, y + 12)
            f.ctext(440, y, t, "s-mono")
        else:
            f.line(616, y, 264, y + 12)
            f.ctext(440, y, t, "s-mono")
            if note:
                f.text(248, y + 16, note, "s-sm", anchor="end")
        y += 29
    f.text(20, 332, "一兩個一樣的，可能只是路上先後顛倒，過一下就好了。三個就當作掉了。", "s-sm")
    f.text(20, 352, "他只說「缺第三段」，沒有說後面有沒有別的洞。補完發現還缺，就再補下一個。", "s-sm")
    return figure(f, "對方一直說同一句話，就是在告訴你掉了哪一段。")


def f_cwnd():
    f = Fig("f-cwnd", 300, "路上最多放幾個封包。從 3 個開始，每個回音多放一個，很快加倍；掉了就砍到一半，從那裡起一趟只加一個")
    f.text(20, 26, "每一趟來回，路上最多放幾個封包（環很大的時候）", "s-head")
    bars = (3, 6, 12, 24, 12, 13, 14, 15, 16)
    for i, n in enumerate(bars):
        x = 60 + i * 84
        f.box(x, 226 - n * 7, 52, n * 7, role="bios" if i == 4 else "c" if i < 4 else "asm", rx=3)
        f.ctext(x + 26, 220 - n * 7, n, "s-key")
        f.ctext(x + 26, 244, f"第 {i + 1} 趟", "s-sm")
    f.text(60 + 4 * 84 - 6, 60, "掉了一個", "s-key")
    f.line(60 + 3 * 84 + 120, 66, 60 + 4 * 84 + 26, 120)
    f.text(20, 270, "一開始不知道路有多寬，所以加得很快；掉過之後知道大概的上限了，就慢慢試。", "s-sm")
    f.text(20, 290, "我們的環只有 8 KB，不到 6 個封包，所以實際上很快就是對方的視窗與環在限制，圖的右半邊幾乎碰不到。", "s-sm")
    return figure(f, "視窗怕對方塞，這個怕路塞；兩個取比較小的。")


def f_probe():
    f = Fig("f-probe", 290, "對方的視窗是 0，打開的那個封包掉了。對方以為我們知道，我們以為還沒打開。我們隔一陣子送 1 個 byte 去問，對方回答的時候帶著新的視窗")
    for x, t in ((260, "我們"), (640, "對方")):
        f.ctext(x, 24, t, "s-key")
        f.raw(f'<line class="axis" x1="{x}" y1="32" x2="{x}" y2="236"/>')
    f.line(636, 50, 264, 62)
    f.ctext(450, 50, "視窗 0", "s-mono")
    f.text(248, 66, "停下來等", "s-sm", anchor="end")
    f.line(636, 92, 470, 98, dashed=True)
    f.text(420, 102, "掉了", "s-key")
    f.ctext(560, 88, "視窗 65535", "s-mono")
    f.text(654, 96, "說過了，等他送", "s-sm")
    f.text(248, 128, "還在等", "s-sm", anchor="end")
    f.line(264, 150, 636, 162)
    f.ctext(450, 150, "1 個 byte", "s-mono")
    f.text(248, 154, "時間到，問一下", "s-sm", anchor="end")
    f.line(636, 180, 264, 192)
    f.ctext(450, 180, "確認，視窗 65535", "s-mono")
    f.line(264, 210, 636, 222)
    f.ctext(450, 210, "繼續送", "s-mono")
    f.text(20, 260, "確認不佔序號，所以掉了也沒有人會重送它。這是少數「掉了會永遠互等」的地方。", "s-sm")
    f.text(20, 280, "放不下的話，那個 byte 對方不收，只回答「還是 0」。下一次等兩倍久。", "s-sm")
    return figure(f, "兩邊都覺得輪到對方，就要有一個人先開口。")


ALL = {"f-wire": f_wire, "f-rto": f_rto, "f-karn": f_karn, "f-back": f_back, "f-later": f_later, "f-dups": f_dups, "f-cwnd": f_cwnd, "f-probe": f_probe}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
