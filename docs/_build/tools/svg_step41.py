#!/usr/bin/env python3
"""寫作用：產生 Step 41 章裡的機制圖，寫進 docs/_build/src/step41.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step41.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step41.py f-lost     # 只印一張

這一章的顏色：紫（c）= 第 0 顆，藍綠（asm）= 第 1 顆，綠（dev）= 鎖、對的結果，橘（bios）= 出錯；沒有顏色 = ring 3、等待。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step41.body.html"


def two(f, y0, y1):
    f.text(20, y0 + 25, "第 0 顆", "s-head")
    f.text(20, y1 + 25, "第 1 顆", "s-head")


def f_lost():
    f = Fig("f-lost", 250, "兩顆同時做 sum++。第 0 顆讀到 5；第 1 顆也讀到 5；第 0 顆寫回 6；第 1 顆也寫回 6。加了兩次，只多一")
    two(f, 40, 160)
    f.labeled(110, 40, 130, 40, "讀 sum：5", role="c")
    f.labeled(330, 40, 130, 40, "加一：6", role="c")
    f.labeled(560, 40, 130, 40, "寫回 6", role="c")
    f.labeled(200, 160, 130, 40, "讀 sum：5", role="asm")
    f.labeled(440, 160, 130, 40, "加一：6", role="asm")
    f.labeled(680, 160, 130, 40, "寫回 6", role="asm")
    f.text(20, 124, "sum", "s-head")
    f.line(90, 120, 880, 120, arrow=False)
    for x, v in ((100, "5"), (640, "6"), (780, "6")):
        f.labeled(x, 104, 44, 32, v, role="bios" if x == 780 else "dev")
    f.line(625, 80, 655, 102)
    f.line(745, 160, 790, 138)
    f.text(20, 236, "時間往右。第 1 顆讀的時候，第 0 顆還沒寫回去。", "s-sm")
    return figure(f, "兩顆都做對了自己的事，結果還是錯的。")


def f_cli():
    f = Fig("f-cli", 210, "關中斷擋得住誰。同一顆 CPU 上的中斷 handler 與被換進來的 task，擋得住；另一顆 CPU 擋不住")
    f.labeled(330, 80, 170, 60, "正在改 sum", sub="第 0 顆，IF = 0", role="c")
    f.labeled(40, 30, 190, 44, "自己這顆的中斷", role="dev")
    f.labeled(40, 140, 190, 44, "自己這顆的別的 task", role="dev")
    f.line(230, 52, 300, 90)
    f.line(230, 162, 300, 128)
    f.line(312, 70, 312, 150, arrow=False)
    f.text(250, 114, "擋住了", "s-sm")
    f.labeled(660, 80, 190, 60, "第 1 顆", sub="一直在跑", role="bios")
    f.line(660, 110, 502, 110)
    f.text(580, 100, "照樣進來", "s-sm", anchor="middle")
    return figure(f, "cli 改的是這一顆 CPU 的旗標，別顆不知道。")


def f_xchg():
    f = Fig("f-xchg", 290, "xchg 做鎖。鎖是 0。第 0 顆拿 1 去換，換出 0，拿到了；第 1 顆拿 1 去換，換出 1，沒拿到，繼續試；第 0 顆寫 0 放掉；第 1 顆再換，換出 0")
    two(f, 40, 180)
    f.text(20, 135, "鎖", "s-head")
    f.line(90, 130, 880, 130, arrow=False)
    f.labeled(120, 40, 130, 44, "xchg 1", sub="換出 0", role="c")
    f.labeled(262, 40, 250, 44, "改共用的資料", role="c")
    f.labeled(524, 40, 110, 44, "寫 0", role="c")
    f.labeled(230, 180, 130, 44, "xchg 1", sub="換出 1", role="asm")
    f.labeled(372, 180, 220, 44, "只讀，等它變 0", dashed=True)
    f.labeled(640, 180, 130, 44, "xchg 1", sub="換出 0", role="asm")
    f.labeled(782, 180, 100, 44, "改資料", role="asm")
    for x, v in ((92, "0"), (190, "1"), (300, "1"), (590, "0"), (706, "1")):
        f.labeled(x, 114, 40, 32, v, role="dev")
    f.text(20, 256, "第 1 顆第一次把 1 換成 1：什麼都沒有改變，但是它知道了「有人在用」。", "s-sm")
    f.text(20, 278, "兩顆真的同時 xchg 也沒關係：硬體會讓它們一前一後，只有一個換得到 0。", "s-sm")
    return figure(f, "看和寫是同一條指令，中間沒有空隙。")


def f_doors():
    f = Fig("f-doors", 300, "大鎖包住整個 kernel。ring 3 有兩個程式同時在跑。進 ring 0 只有一道門：system call、中斷、例外。第 0 顆拿著鎖在裡面，第 1 顆在門口等")
    f.box(20, 20, 860, 70)
    f.text(34, 42, "ring 3：兩顆同時跑，沒有鎖", "s-head")
    f.labeled(330, 32, 150, 44, "程式 A", sub="第 0 顆", role="c")
    f.labeled(600, 32, 150, 44, "程式 B", sub="第 1 顆", role="asm")
    f.box(20, 160, 860, 100, role="dev")
    f.text(34, 184, "ring 0：一次一顆", "s-head")
    f.labeled(330, 184, 150, 56, "kernel", sub="第 0 顆，拿著大鎖", role="c")
    f.labeled(600, 108, 150, 40, "在門口空轉", role="asm", dashed=True)
    f.line(405, 76, 405, 182)
    f.line(675, 76, 675, 106)
    f.text(415, 130, "int 0x80、中斷、例外", "s-sm")
    f.text(760, 132, "klock_enter", "s-sm")
    f.text(20, 286, "裡面的程式都假設「只有我」。現在這句話又是真的了。", "s-sm")
    return figure(f, "不是保護某個變數，是保護「在 kernel 裡」這件事。")


def f_follow():
    f = Fig("f-follow", 260, "鎖跟著 CPU 走。第 0 顆：A 在 ring 3，進 kernel 時拿鎖，schedule 換成 B，B 回 ring 3 時放鎖。鎖從 A 的時候拿到 B 的時候")
    f.text(20, 66, "第 0 顆", "s-head")
    xs = ((100, 110, "A，ring 3", None), (222, 150, "A，ring 0", "c"), (384, 130, "schedule", "c"), (526, 150, "B，ring 0", "c"), (688, 110, "B，ring 3", None))
    for x, w, t, r in xs:
        f.labeled(x, 40, w, 44, t, role=r)
    f.labeled(222, 112, 454, 34, "拿著大鎖", role="dev")
    f.line(216, 170, 216, 100, dashed=True)
    f.line(682, 170, 682, 100, dashed=True)
    f.text(216, 188, "拿：A 進來", "s-lbl", anchor="middle")
    f.text(682, 188, "放：B 出去", "s-lbl", anchor="middle")
    f.text(20, 230, "A 的堆疊上還留著「出去時要放」的那一段。等它下次被換進來，那時的 CPU 一定拿著鎖，所以剛好又對了。", "s-sm")
    return figure(f, "拿的人和放的人不一樣，次數還是對的。")


def f_exits():
    f = Fig("f-exits", 280, "回 ring 3 的路。一般的 system call、中斷、例外，與 fork 的子行程，都經過同一個標籤後面的 klock_exit；第一次進 ring 3 的 enter_user 自己放")
    rows = (("system call、中斷、例外", "C 函式回來"), ("fork 的子行程，第一次", "task_switch 直接 ret 到標籤"), ("signal 的處理函式", "只改了框架裡的 eip"))
    for i, (a, b) in enumerate(rows):
        f.labeled(20, 24 + 58 * i, 270, 46, a, sub=b, role="c")
        f.line(290, 47 + 58 * i, 378, 105)
    f.labeled(380, 82, 200, 46, "..._return 標籤", sub="klock_exit", role="dev")
    f.labeled(20, 208, 270, 46, "新程式，第一次", sub="enter_user", role="c")
    f.labeled(380, 208, 200, 46, "cli、klock_release", role="dev")
    f.line(290, 231, 378, 231)
    f.labeled(690, 140, 160, 56, "iret", sub="ring 3")
    f.line(580, 105, 688, 158)
    f.line(580, 231, 688, 180)
    return figure(f, "兩個出口，各放一次。")


def f_idle():
    f = Fig("f-idle", 280, "閒著的 CPU。cpu_idle 放掉鎖、hlt；中斷來了，回去的位址是 cpu_idle_wake，所以 klock_enter 拿鎖；handler 做完，klock_exit 放鎖；回到 cpu_idle_wake，cli，再拿一次")
    xs = ((90, 90, "放", "dev"), (188, 170, "sti; hlt", None), (366, 90, "拿", "dev"), (464, 130, "handler", "c"), (602, 90, "放", "dev"), (700, 60, "cli", None), (768, 90, "拿", "dev"))
    f.text(20, 66, "第 0 顆", "s-head")
    for x, w, t, r in xs:
        f.labeled(x, 40, w, 44, t, role=r, dashed=t.startswith("sti"))
    for x, w in ((20, 66), (456, 146), (858, 26)):
        f.box(x, 104, w, 16, role="dev", rx=3)
    f.text(529, 138, "拿著", "s-sm", anchor="middle")
    f.text(273, 118, "沒有拿：別顆進得來", "s-sm", anchor="middle")
    f.line(361, 176, 361, 90)
    f.text(361, 194, "中斷", "s-lbl", anchor="middle")
    f.text(20, 232, "被打斷的是 ring 0，可是沒有拿著鎖。整個 kernel 只有這一段是這樣。", "s-sm")
    f.text(20, 254, "怎麼認得：hlt 的下一條指令一定是 cpu_idle_wake，回去的位址等於它，就是這個情況。", "s-sm")
    return figure(f, "handler 自己拿、自己放，回來之後 idle 再拿一次。")


def f_percpu():
    f = Fig("f-percpu", 290, "哪些變數每顆一份。每顆一份：在跑誰、idle、時間片、需要重排。大家共用、靠大鎖：task 的環、頁框的 bitmap、heap、檔案系統")
    for i, r in enumerate(("c", "asm")):
        x = 20 + 440 * i
        f.text(x, 30, f"cpu[{i}]", "s-head")
        for k, (t, s) in enumerate((("running", "現在在跑誰"), ("idle", "pid 0" if i == 0 else "idles[1]"), ("slice", "還剩幾個 tick"), ("need_resched", "該換人了"))):
            f.labeled(x + 104 * k, 42, 98, 50, t, sub=s, role=r)
    f.text(20, 136, "共用，大鎖保護", "s-head")
    for k, (t, s) in enumerate((("task 的環", "schedule"), ("頁框的 bitmap", "pmm"), ("heap", "kmalloc"), ("行程表", "process"), ("檔案系統", "fat、journal"), ("螢幕", "vga"))):
        f.labeled(20 + 143 * k, 148, 135, 50, t, sub=s, role="dev")
    f.text(20, 236, "問自己：兩顆 CPU 應該看到同一個值嗎？應該，就要鎖。不應該，就要兩份。", "s-sm")
    f.text(20, 260, "把每顆一份的東西放成一份，鎖得再好也沒有用：第 1 顆會以為自己在跑第 0 顆的 task。", "s-sm")
    return figure(f, "鎖解決「同時改」，不解決「本來就不是同一個」。")


FIGS = [f_lost, f_cli, f_xchg, f_doors, f_follow, f_exits, f_idle, f_percpu]
if __name__ == "__main__":
    figs = {}
    for fn in FIGS:
        h = fn()
        figs[h.split('id="')[1].split('"')[0]] = h
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
