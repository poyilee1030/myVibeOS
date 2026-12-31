#!/usr/bin/env python3
"""寫作用：產生 Step 42 章裡的機制圖，寫進 docs/_build/src/step42.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step42.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step42.py f-two      # 只印一張

這一章的顏色：紫（c）= 第 0 顆，藍綠（asm）= 第 1 顆，綠（dev）= 對的結果、鎖，橘（bios）= 出錯；沒有顏色 = 閒著、等待。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step42.body.html"


def two(f, y0, y1, dy=26):
    f.text(20, y0 + dy, "第 0 顆", "s-head")
    f.text(20, y1 + dy, "第 1 顆", "s-head")


def f_two():
    f = Fig("f-two", 250, "一份接一份：第 0 顆先算 A，再算 B，第 1 顆閒著。兩份同時：第 0 顆算 A，第 1 顆算 B，一半的時間就做完")
    two(f, 30, 84)
    f.labeled(100, 30, 180, 42, "算 A", role="c")
    f.labeled(290, 30, 180, 42, "算 B", role="c")
    f.labeled(100, 84, 370, 42, "閒著", dashed=True)
    f.text(285, 154, "一份接一份", "s-lbl", anchor="middle")
    f.labeled(600, 30, 180, 42, "算 A", role="c")
    f.labeled(600, 84, 180, 42, "算 B", role="asm")
    f.text(690, 154, "兩份同時", "s-lbl", anchor="middle")
    f.line(100, 184, 470, 184)
    f.text(285, 206, "大約 54 個 tick", "s-sm", anchor="middle")
    f.line(600, 184, 780, 184)
    f.text(690, 206, "大約 27 個 tick", "s-sm", anchor="middle")
    f.text(20, 238, "要做的事一樣多，只是不再排隊。只有一份的話，兩顆也不會讓它變快。", "s-sm")
    return figure(f, "程式碼沒有變快，是同一段時間裡有兩顆在做事。")


def f_ring():
    f = Fig("f-ring", 310, "只有一個環。pid 0 是 READY，A 在第 0 顆上 RUNNING，netd 是 BLOCKED，B 在第 1 顆上 RUNNING，C 是 READY。第 1 顆的 idle 不在環上")
    xs = ((40, "pid 0", "READY", None), (210, "netd", "BLOCKED", None), (380, "A", "RUNNING", "c"), (550, "B", "RUNNING", "asm"), (720, "C", "READY", "dev"))
    for i, (x, t, s, r) in enumerate(xs):
        f.labeled(x, 100, 130, 52, t, sub=s, role=r)
        if i:
            f.line(x - 40, 126, x - 2, 126)
    f.path("M 785 152 L 785 186 L 105 186 L 105 154")
    f.labeled(370, 20, 150, 40, "第 0 顆 running", role="c")
    f.labeled(540, 20, 150, 40, "第 1 顆 running", role="asm")
    f.line(445, 60, 445, 98)
    f.line(615, 60, 615, 98)
    f.labeled(720, 210, 130, 46, "idle", sub="第 1 顆的，不在環上", dashed=True)
    f.text(20, 236, "第 1 顆的時間片用完：從 B 的下一個找起，C 是 READY，就換它。", "s-sm")
    f.text(20, 258, "如果沒有 C：pid 0 是 READY，但它只在第 0 顆上跑，跳過；A 正在跑，也跳過；所以繼續跑 B。", "s-sm")
    f.text(20, 292, "整個環由大鎖保護，所以兩顆不會同時在挑。", "s-sm")
    return figure(f, "RUNNING 這個狀態本來就在，現在它的意思變成「有人在跑它，別碰」。")


def f_clocks():
    f = Fig("f-clocks", 300, "PIT 經過 8259 只進第 0 顆，第 0 顆加 pit_ticks、叫醒睡到時間的、扣自己的時間片。第 1 顆用自己 local APIC 裡的計時器，只扣自己的時間片")
    f.labeled(30, 40, 110, 46, "PIT", sub="100 Hz")
    f.labeled(190, 40, 110, 46, "8259")
    f.line(140, 63, 188, 63)
    f.line(300, 63, 368, 63)
    f.box(370, 24, 500, 96, role="c")
    f.text(386, 48, "第 0 顆", "s-head")
    f.labeled(470, 40, 130, 60, "pit_ticks++", sub="開機以來的時間", role="c")
    f.labeled(608, 40, 124, 60, "叫醒", sub="睡到時間的人", role="c")
    f.labeled(740, 40, 120, 60, "扣時間片", sub="自己的", role="c")
    f.box(370, 150, 500, 96, role="asm")
    f.text(386, 174, "第 1 顆", "s-head")
    f.labeled(470, 166, 190, 60, "local APIC timer", sub="在這一顆裡面", role="asm")
    f.line(660, 196, 738, 196)
    f.labeled(740, 166, 120, 60, "扣時間片", sub="自己的", role="asm")
    f.text(30, 188, "PIT 的中斷不會進來", "s-sm")
    f.line(190, 184, 360, 184, arrow=False, dashed=True)
    f.text(20, 282, "開機以來的時間只能有一個人加。兩顆都加的話，sleep 1 秒會變成半秒。", "s-sm")
    return figure(f, "每顆各有一個鬧鐘，但是只有一顆看時鐘。")


def f_eoi():
    f = Fig("f-eoi", 230, "兩種中斷控制器，各收各的 EOI。鍵盤、PIT、網卡經過 8259，EOI 送給 8259。計時器與 IPI 是 local APIC 送的，EOI 送給 local APIC")
    f.labeled(30, 30, 190, 48, "鍵盤、PIT、網卡")
    f.labeled(290, 30, 150, 48, "8259", role="c")
    f.labeled(520, 30, 180, 48, "irq_handler", role="c")
    f.line(220, 54, 288, 54)
    f.line(440, 46, 518, 46)
    f.line(520, 64, 442, 64)
    f.text(720, 58, "EOI：outb 0x20", "s-sm")
    f.labeled(30, 126, 190, 48, "計時器、別顆送來的")
    f.labeled(290, 126, 150, 48, "local APIC", role="asm")
    f.labeled(520, 126, 180, 48, "lapic_handler", role="asm")
    f.line(220, 150, 288, 150)
    f.line(440, 142, 518, 142)
    f.line(520, 160, 442, 160)
    f.text(720, 154, "EOI：寫 0xFEE000B0", "s-sm")
    f.text(20, 214, "送錯了，那個控制器會以為上一個還沒做完，同級與更低級的都不再送。", "s-sm")
    return figure(f, "誰送來的，就回給誰。")


def f_kick():
    f = Fig("f-kick", 320, "第 0 顆叫醒 T，看到第 1 顆 halted，送 VEC_KICK，第 1 顆馬上醒來拿鎖、挑到 T。沒有這個中斷的話，第 1 顆要等自己的下一個 tick，最多晚 10 ms")
    two(f, 40, 130)
    f.labeled(100, 40, 160, 44, "T 變成 READY", role="c")
    f.labeled(270, 40, 130, 44, "送 VEC_KICK", role="c")
    f.labeled(410, 40, 460, 44, "繼續做自己的事", role="c")
    f.labeled(100, 130, 270, 44, "hlt", sub="halted = 1", dashed=True)
    f.labeled(380, 130, 130, 44, "拿大鎖、挑", role="asm")
    f.labeled(520, 130, 350, 44, "跑 T", role="asm")
    f.line(360, 84, 384, 128)
    f.text(20, 236, "沒有送", "s-head")
    f.labeled(100, 210, 560, 44, "hlt", sub="T 在環上等著，沒有人告訴它", dashed=True)
    f.labeled(670, 210, 90, 44, "tick", role="bios")
    f.labeled(770, 210, 100, 44, "跑 T", role="asm")
    f.text(20, 296, "有自己的時鐘，所以沒送也不會永遠睡著，只是每一次都可能晚到 10 ms。", "s-sm")
    return figure(f, "CPU 之間也用中斷說話。")


def f_window():
    f = Fig("f-window", 270, "從看完環到 hlt 之間不會漏掉。拿著大鎖看環、設 halted，別顆這時進不來。放掉大鎖到 hlt 之間中斷關著，這時送來的先記著，sti 之後 hlt 一開始就被它叫醒")
    xs = ((100, 130, "看環：沒有", "asm"), (240, 130, "halted = 1", "asm"), (380, 110, "放大鎖", "dev"), (500, 90, "sti", "asm"), (600, 100, "hlt", None))
    f.text(20, 66, "第 1 顆", "s-head")
    for x, w, t, r in xs:
        f.labeled(x, 40, w, 44, t, role=r)
    f.box(100, 100, 280, 16, role="dev", rx=3)
    f.text(240, 134, "拿著大鎖：沒有人改得了環", "s-sm", anchor="middle")
    f.box(384, 100, 210, 16, role="bios", rx=3)
    f.text(492, 134, "中斷關著：來的先記著", "s-sm", anchor="middle")
    f.text(20, 186, "第 0 顆", "s-head")
    f.labeled(400, 160, 200, 44, "T 變成 READY，送中斷", role="c")
    f.line(600, 182, 648, 90)
    f.text(712, 186, "一 hlt 就醒", "s-sm")
    f.text(20, 246, "別顆要先拿到大鎖才能把 T 放上環。拿到的時候，halted 一定已經是 1，所以一定會送。", "s-sm")
    return figure(f, "Step 25 的「看完、還沒睡」又回來一次，這次是兩顆 CPU 之間的。")


def f_stale():
    f = Fig("f-stale", 300, "第 1 顆的程式一直寫位址 V，TLB 記得 V 對到頁框 F。第 0 顆把 F 搬到硬碟、還掉、給別人。第 1 顆的 TLB 沒有清，還在寫 F，寫到別人的資料")
    f.labeled(30, 40, 190, 56, "程式一直寫 V", sub="第 1 顆，ring 3", role="asm")
    f.labeled(300, 40, 190, 56, "第 1 顆的 TLB", sub="V → 頁框 F", role="bios")
    f.labeled(640, 40, 220, 56, "頁框 F", sub="已經是別人的了", role="bios")
    f.line(220, 68, 298, 68)
    f.line(490, 68, 638, 68)
    f.text(564, 58, "照樣寫", "s-sm", anchor="middle")
    f.labeled(30, 170, 190, 56, "第 0 顆", sub="記憶體不夠，要搬", role="c")
    f.labeled(300, 170, 190, 56, "page table", sub="V → 在硬碟上", role="c")
    f.labeled(640, 170, 220, 56, "硬碟", sub="搬走那一刻的內容", role="dev")
    f.line(220, 198, 298, 198)
    f.line(490, 198, 638, 198)
    f.line(395, 168, 395, 98, dashed=True)
    f.text(410, 138, "invlpg 只清得到第 0 顆自己的", "s-sm")
    f.text(20, 278, "之後寫的那幾筆不在硬碟上，讀回來就少了；而且寫壞了另一個行程的頁。", "s-sm")
    return figure(f, "改了 page table，別顆不知道。")


def f_door():
    f = Fig("f-door", 320, "第 0 顆拿著大鎖，設 stale，送 VEC_KICK。第 1 顆從 ring 3 進來，在大鎖外面等，at_door 是 1。第 0 顆看到了才搬頁。放掉大鎖之後，第 1 顆拿到鎖，先清 TLB，再回 ring 3，寫 V 就會 #PF")
    two(f, 40, 150)
    f.labeled(100, 40, 150, 48, "stale[1] = 1", sub="送 VEC_KICK", role="c")
    f.labeled(258, 40, 120, 48, "等 at_door", role="c")
    f.labeled(386, 40, 200, 48, "看 PTE、搬走、還頁框", role="c")
    f.labeled(594, 40, 90, 48, "放大鎖", role="dev")
    f.labeled(100, 150, 130, 48, "ring 3：寫 V", role="asm")
    f.labeled(238, 150, 446, 48, "在大鎖外面空轉", sub="at_door[1] = 1，不在 ring 3 了", dashed=True)
    f.labeled(692, 150, 90, 48, "清 TLB", role="dev")
    f.labeled(790, 150, 90, 48, "#PF", sub="讀回來", role="asm")
    f.line(200, 88, 234, 148)
    f.line(330, 148, 330, 90, dashed=True)
    f.line(660, 88, 700, 148)
    f.text(20, 246, "第 0 顆不需要第 1 顆回答「清好了」。只要知道它不在 ring 3，就可以放心改。", "s-sm")
    f.text(20, 270, "第 1 顆要再碰到使用者的記憶體，一定先經過這道門，門後面第一件事就是清 TLB。", "s-sm")
    f.text(20, 304, "大鎖本來是「進來的人排隊」，這裡反過來用：把人叫進來排隊，他就不在外面了。", "s-sm")
    return figure(f, "先讓它停住，再動它的東西。")


def f_late():
    f = Fig("f-late", 290, "第 1 顆寫一頁共用過的頁，#PF，錯誤碼說頁在、不准寫。它在大鎖外面等。第 0 顆把那一頁搬走。第 1 顆進來，照舊的錯誤碼以為是亂寫；看現在的 PTE 才知道要讀回來")
    two(f, 40, 130)
    f.labeled(330, 40, 230, 44, "搬走那一頁", sub="它停在門口，可以動", role="c")
    f.labeled(100, 130, 200, 44, "寫 V：#PF", sub="錯誤碼 7：頁在，不准寫", role="asm")
    f.labeled(308, 130, 270, 44, "在大鎖外面空轉", dashed=True)
    f.labeled(586, 130, 120, 44, "page_fault", role="asm")
    f.line(646, 174, 580, 214)
    f.line(646, 174, 760, 214)
    f.labeled(470, 216, 190, 46, "照錯誤碼", sub="殺掉沒有錯的程式", role="bios")
    f.labeled(680, 216, 200, 46, "看現在的 PTE", sub="從硬碟讀回來", role="dev")
    f.text(20, 244, "錯誤碼是「那一刻」的樣子，", "s-sm")
    f.text(20, 266, "等完鎖，那一刻已經過了。", "s-sm")
    return figure(f, "等鎖的時候，世界會變。")


FIGS = [f_two, f_ring, f_clocks, f_eoi, f_kick, f_window, f_stale, f_door, f_late]
if __name__ == "__main__":
    figs = {}
    for fn in FIGS:
        h = fn()
        figs[h.split('id="')[1].split('"')[0]] = h
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
