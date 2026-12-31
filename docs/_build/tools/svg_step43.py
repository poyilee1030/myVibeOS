#!/usr/bin/env python3
"""寫作用：產生 Step 43 章裡的機制圖，寫進 docs/_build/src/step43.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step43.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step43.py f-queue    # 只印一張

這一章的顏色：紫（c）= 第 0 顆，藍綠（asm）= 第 1 顆，綠（dev）= 對的結果、鎖，橘（bios）= 出錯；沒有顏色 = 閒著、等待。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step43.body.html"


def two(f, y0, y1, dy=26):
    f.text(20, y0 + dy, "第 0 顆", "s-head")
    f.text(20, y1 + dy, "第 1 顆", "s-head")


def f_queue():
    f = Fig("f-queue", 300, "只有大鎖：第 0 顆在 kernel 裡，第 1 顆在門口等，輪流進去。拆開之後：兩顆同時各做各的 #PF，只有拿頁框的一小段會互相等")
    f.text(20, 28, "只有大鎖", "s-lbl")
    two(f, 40, 92)
    f.labeled(100, 40, 60, 40, "算", role="c")
    f.labeled(164, 40, 170, 40, "#PF", role="c")
    f.labeled(338, 40, 60, 40, "算", role="c")
    f.labeled(402, 40, 110, 40, "等", dashed=True)
    f.labeled(516, 40, 170, 40, "#PF", role="c")
    f.labeled(100, 92, 90, 40, "算", role="asm")
    f.labeled(194, 92, 140, 40, "等", dashed=True)
    f.labeled(338, 92, 174, 40, "#PF", role="asm")
    f.labeled(516, 92, 60, 40, "算", role="asm")
    f.labeled(580, 92, 106, 40, "等", dashed=True)
    f.text(20, 172, "拆開之後", "s-lbl")
    two(f, 184, 236)
    for y, r, xs in ((184, "c", (100, 338)), (236, "asm", (130, 368))):
        if r == "asm":
            f.labeled(100, y, 26, 40, "", role=r)
        for x in xs:
            f.labeled(x, y, 60, 40, "算", role=r)
            f.labeled(x + 64, y, 20, 40, "", role="dev")
            f.labeled(x + 88, y, 146, 40, "填 0", role=r)
    f.text(626, 208, "綠色：拿一個頁框，", "s-sm")
    f.text(626, 226, "這一段才要鎖", "s-sm")
    f.text(626, 262, "同樣兩輪，早一點做完", "s-sm")
    return figure(f, "真正花時間的是填 4096 個 0，那時寫的是自己的頁，不用擋別人。")


def f_who():
    f = Fig("f-who", 300, "讓別人等最久的，單位是百萬個週期。memory：#PF 808、munmap 112。heap：#PF 430、getpid 70。fork：#PF 268、exit 191、fork 128。pipe：read 248、write 216")
    rows = (("memory", (("#PF", 808, "bios"), ("munmap", 112, None))),
            ("heap", (("#PF", 430, "bios"), ("getpid", 70, "asm"))),
            ("fork", (("#PF", 268, "bios"), ("exit", 191, None), ("fork", 128, None))),
            ("pipe", (("read", 248, "asm"), ("write", 216, "asm"))))
    k = 0.8
    for i, (name, parts) in enumerate(rows):
        y, x = 24 + i * 56, 110.0
        f.text(20, y + 27, name, "s-head")
        for what, n, role in parts:
            f.labeled(x, y, n * k - 3, 42, what, sub=str(n), role=role)
            x += n * k
    f.text(20, 276, "橘色和藍綠色的，這一章都拿出大鎖了。灰色的還在裡面。只呼叫 getpid 的那一種沒有畫：拆了也沒有比較快。", "s-sm")
    return figure(f, "先看數字再決定，不然會去拆 kernel heap。")


def f_cross():
    f = Fig("f-cross", 260, "第 0 顆拿著 pipe 的鎖，等大鎖。第 1 顆拿著大鎖，要關掉同一條 pipe，等 pipe 的鎖。兩顆都不會放")
    two(f, 40, 150)
    f.labeled(100, 40, 170, 46, "拿到 pipe 的鎖", sub="要讀東西", role="c")
    f.labeled(280, 40, 200, 46, "緩衝區在硬碟上", sub="要大鎖才能讀回來", role="c")
    f.labeled(490, 40, 200, 46, "等大鎖……", dashed=True)
    f.labeled(100, 150, 170, 46, "拿到大鎖", sub="close()", role="asm")
    f.labeled(280, 150, 200, 46, "要關掉同一條 pipe", sub="要改 open[]", role="asm")
    f.labeled(490, 150, 200, 46, "等 pipe 的鎖……", dashed=True)
    f.path("M 690 63 C 800 63, 800 116, 280 116 C 185 116, 185 130, 185 148")
    f.path("M 690 173 C 860 173, 860 104, 280 104 C 185 104, 185 100, 185 88")
    f.text(20, 236, "箭頭：在等誰手上的東西。繞成一圈，就沒有人走得下去。兩顆的中斷都關著，連時鐘都不會來。", "s-sm")
    return figure(f, "兩邊各自看都沒有錯，錯的是順序不一樣。")


def f_order():
    f = Fig("f-order", 330, "鎖的順序，由上往下拿：大鎖、共用的頁框、pipe、排程、頁框的帳。往下拿可以，跳過也可以，往上拿會停機")
    rows = (("1  大鎖", "檔案、網路、行程表、heap、swap", "dev"), ("2  共用的頁框（16 把）", "一頁正在被分開", "dev"), ("3  pipe（每條一把）", "環、兩端還開著嗎", "dev"),
            ("4  排程", "task 的環、每一條 wait queue", "dev"), ("5  頁框的帳", "bitmap、還欠幾個", "dev"))
    for i, (t, s, r) in enumerate(rows):
        f.labeled(300, 20 + i * 54, 300, 44, t, sub=s, role=r)
    f.path("M 296 42 C 220 42, 220 204, 296 204")
    f.text(60, 128, "拿著大鎖叫醒人：1 → 4", "s-sm")
    f.path("M 604 150 C 690 150, 690 204, 604 204")
    f.text(690, 182, "sleep_on_lock：3 → 4", "s-sm")
    f.path("M 604 138 C 690 138, 690 42, 604 42", dashed=True)
    f.text(690, 88, "3 → 1：停機", "s-sm")
    f.text(40, 312, "不用每一把都拿，可以跳過。只有一條規則：不能往回走。", "s-sm")
    return figure(f, "有固定的順序，等的關係就繞不成一圈。")


def f_free():
    f = Fig("f-free", 300, "從 ring 3 進來，klock_enter 看是哪一種。#PF、pipe、getpid 走右邊的快路，不拿大鎖；其他先拿大鎖。快路上遇到硬碟、頁框不夠、程式錯了，就用 klock_need 去拿大鎖，再從頭看一次")
    f.labeled(30, 110, 130, 50, "ring 3", sub="int 0x80、#PF、IRQ")
    f.labeled(210, 110, 140, 50, "klock_enter", sub="這一趟是什麼？", role="c")
    f.line(160, 135, 208, 135)
    f.labeled(430, 30, 230, 56, "小鎖就夠", sub="#PF、pipe、getpid、sbrk", role="dev")
    f.labeled(430, 190, 230, 56, "拿大鎖", sub="其他全部", role="asm")
    f.line(350, 125, 428, 66)
    f.line(350, 145, 428, 210)
    f.labeled(740, 110, 130, 50, "klock_exit", sub="手上有就放", role="c")
    f.line(660, 66, 744, 108)
    f.line(660, 210, 744, 162)
    f.line(545, 86, 545, 188)
    f.text(555, 124, "不夠用：klock_need", "s-sm")
    f.text(555, 142, "硬碟、頁框不夠、", "s-sm")
    f.text(555, 160, "程式錯了", "s-sm")
    f.text(20, 284, "走快路的時候中斷一直關著，所以不會被打斷，也不會在這一顆上換人（除非自己去睡）。", "s-sm")
    return figure(f, "多半的時候走上面那一條，走不下去才去下面排隊。")


def f_cow():
    f = Fig("f-cow", 320, "一個頁框兩個人用，只答應過一個新的。沒有鎖：兩顆都看到還有別人，都拿一個新的，答應的數目變成負一。有鎖：第一顆抄完、離開，第二顆再看時只剩自己，不用抄")
    f.text(20, 26, "一開始：頁框 F 有兩個人用，另外答應過 1 個新的", "s-lbl")
    f.text(20, 58, "沒有鎖", "s-lbl")
    two(f, 66, 116)
    f.labeled(100, 66, 190, 40, "還有別人嗎？有", role="c")
    f.labeled(300, 66, 210, 40, "拿一個新的，抄", role="c")
    f.labeled(130, 116, 190, 40, "還有別人嗎？有", role="asm")
    f.labeled(330, 116, 210, 40, "也拿一個新的，抄", role="asm")
    f.labeled(570, 80, 300, 60, "答應 1 個，用掉 2 個", sub="多用的那個，是答應給別人的", role="bios")
    f.text(20, 196, "拿著同一把鎖", "s-lbl")
    two(f, 204, 254)
    f.labeled(100, 204, 300, 40, "還有別人嗎？有。抄，離開 F", role="c")
    f.labeled(130, 254, 270, 40, "等", dashed=True)
    f.labeled(406, 254, 150, 40, "再問：沒有了", role="asm")
    f.labeled(570, 218, 300, 60, "答應 1 個，用掉 1 個", sub="後來的那個直接用 F，不用抄", role="dev")
    return figure(f, "問和做要在同一把鎖裡面。")


def f_sleep():
    f = Fig("f-sleep", 330, "先放鎖再排隊：讀的人放掉 pipe 的鎖之後、排隊之前，寫的人放進一個 byte、叫醒，queue 是空的，沒有人醒；讀的人接著睡下去，永遠不醒。先排隊再放鎖：寫的人拿到鎖時，讀的人已經在 queue 上")
    f.text(20, 26, "先放鎖，再排隊", "s-lbl")
    f.text(20, 60, "讀的人", "s-head")
    f.text(20, 112, "寫的人", "s-head")
    f.labeled(100, 36, 120, 40, "環是空的", role="asm")
    f.labeled(226, 36, 90, 40, "放鎖", role="dev")
    f.labeled(590, 36, 110, 40, "排隊、睡", role="asm")
    f.labeled(706, 36, 164, 40, "永遠不醒", role="bios")
    f.labeled(322, 88, 120, 40, "拿鎖、放東西", role="c")
    f.labeled(448, 88, 136, 40, "叫醒：沒有人", role="c")
    f.text(20, 178, "先排隊，再放鎖", "s-lbl")
    f.text(20, 212, "讀的人", "s-head")
    f.text(20, 264, "寫的人", "s-head")
    f.labeled(100, 188, 120, 40, "環是空的", role="asm")
    f.labeled(226, 188, 110, 40, "排隊", role="asm")
    f.labeled(342, 188, 90, 40, "放鎖", role="dev")
    f.labeled(438, 188, 136, 40, "睡", dashed=True)
    f.labeled(706, 188, 164, 40, "醒來，再看一次", role="asm")
    f.labeled(226, 240, 206, 40, "等 pipe 的鎖", dashed=True)
    f.labeled(438, 240, 130, 40, "拿鎖、放東西", role="c")
    f.labeled(574, 240, 126, 40, "叫醒：找到他", role="c")
    f.text(20, 314, "寫的人一定要先拿到鎖才能改環。拿得到，就表示讀的人已經排好了。", "s-sm")
    return figure(f, "Step 25 的 lost wakeup，換成鎖來擋。")


def f_hand():
    f = Fig("f-hand", 270, "A 拿 ring_lock、標成 BLOCKED、切換到 B；B 一上來先放掉 ring_lock。這段時間第 1 顆想叫醒 A，要等 ring_lock，等到的時候 A 已經離開自己的堆疊")
    two(f, 40, 150)
    f.labeled(100, 40, 110, 44, "A：拿鎖", role="dev")
    f.labeled(216, 40, 150, 44, "A：BLOCKED", role="c")
    f.labeled(372, 40, 130, 44, "task_switch", role="c")
    f.labeled(508, 40, 130, 44, "B：放鎖", role="dev")
    f.labeled(644, 40, 226, 44, "B 接著跑", role="c")
    f.box(100, 94, 538, 14, role="dev", rx=3)
    f.text(369, 126, "ring_lock 一直有人拿著。拿的是 A，放的是 B", "s-sm", anchor="middle")
    f.labeled(250, 150, 388, 44, "要叫醒 A：等 ring_lock", dashed=True)
    f.labeled(644, 150, 226, 44, "A 變成 READY，可以跑", role="asm")
    f.text(20, 236, "第 1 顆看得到 A 的時候，A 的堆疊上已經沒有人了，拿去跑很安全。", "s-sm")
    f.text(20, 256, "鎖跟著 CPU 走，所以前一個 task 拿、後一個 task 放，沒有問題。", "s-sm")
    return figure(f, "切換做到一半的樣子，不能讓別顆看到。")


def f_unmap():
    f = Fig("f-unmap", 290, "第 0 顆拿著大鎖，清掉 PTE、清自己的 TLB，送中斷給每一顆，等它們都到門口，才把頁框還掉。第 1 顆走到門口等，進來時先清 TLB，再碰那一頁就是 #PF")
    two(f, 40, 150)
    f.labeled(100, 40, 130, 44, "PTE = 0", sub="invlpg 自己的", role="c")
    f.labeled(236, 40, 120, 44, "送 VEC_KICK", role="c")
    f.labeled(362, 40, 130, 44, "等大家到齊", dashed=True)
    f.labeled(498, 40, 130, 44, "還頁框", role="c")
    f.labeled(634, 40, 100, 44, "放大鎖", role="dev")
    f.labeled(100, 150, 270, 44, "TLB 還記得舊的", sub="這時頁框還沒有給別人，讀到也沒關係", role="asm")
    f.labeled(376, 150, 352, 44, "在門口等", dashed=True)
    f.labeled(734, 150, 136, 44, "清 TLB", sub="再碰就是 #PF", role="asm")
    f.line(320, 84, 384, 148)
    f.line(430, 148, 430, 86, dashed=True)
    f.text(440, 122, "到了", "s-sm")
    f.line(684, 84, 738, 148)
    f.text(20, 236, "重點是順序：要等每一顆都不會再用舊的翻譯，頁框才能給別人。", "s-sm")
    f.text(20, 258, "在 hlt 的那幾顆也會被叫起來，因為它們的 TLB 一樣記得 kernel 的頁。", "s-sm")
    return figure(f, "使用者的頁問一顆，kernel 的頁問全部。")


FIGS = [f_queue, f_who, f_cross, f_order, f_free, f_cow, f_sleep, f_hand, f_unmap]
if __name__ == "__main__":
    figs = {}
    for fn in FIGS:
        h = fn()
        figs[h.split('id="')[1].split('"')[0]] = h
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
