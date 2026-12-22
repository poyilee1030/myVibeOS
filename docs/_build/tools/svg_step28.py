#!/usr/bin/env python3
"""寫作用：產生 Step 28 章裡的機制圖，寫進 docs/_build/src/step28.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step28.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step28.py f-frame    # 只印一張

這一章的顏色：綠（dev）= 使用者程式（ring 3），藍綠（asm）= 使用者的處理函式，紫（c）= kernel，橘（bios）= signal 本身、出錯的地方。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step28.body.html"


def lane(f, y, h, name):
    f.raw(f'<rect x="10" y="{y}" width="880" height="{h}" rx="6" fill="var(--panel-2)" fill-opacity="0.35"/>')
    f.text(20, y + 18, name, "s-head")


def f_split():
    f = Fig("f-split", 270, "送和收是兩件事。上面是送的人：IRQ1 看到 Ctrl+C，在 loop 的 PCB 設 pending 的第 2 個位元，就結束了。"
            "下面是 loop 自己：在 ring 3 轉，被中斷打斷、進 kernel，要回 ring 3 之前看到 pending，自己走 task_exit_with(130)")
    lane(f, 14, 96, "送的人：IRQ1（那時在跑的可能是任何人）")
    f.labeled(300, 44, 170, 48, "看到 Ctrl+C", role="c")
    f.labeled(520, 44, 190, 48, "pending |= 1 << 2", role="bios", title_cls="s-mono")
    f.line(470, 68, 518, 68)
    f.text(730, 73, "送的人做完了", "s-sm")
    lane(f, 124, 96, "收的人：loop 自己")
    f.labeled(30, 154, 190, 48, "ring 3：for (;;)", role="dev", title_cls="s-mono")
    f.labeled(300, 154, 170, 48, "被中斷，進 kernel", role="c")
    f.labeled(520, 154, 190, 48, "要回 ring 3 了：看一下", role="c")
    f.labeled(750, 154, 130, 48, "結束，130", role="bios", title_cls="s-key")
    f.line(220, 178, 298, 178)
    f.line(470, 178, 518, 178)
    f.line(710, 178, 748, 178)
    f.path("M615,92 L615,152", dashed=True)
    f.text(20, 252, "送的人只碰一個位元；結束的動作由目標自己做，在它手上沒有鎖、沒有做到一半的事的時候。", "s-sm")
    return figure(f, "這一章的圖：綠色是使用者程式、藍綠是它的處理函式、紫色是 kernel、橘色是 signal 與出錯的地方。")


def f_door():
    f = Fig("f-door", 300, "回 ring 3 只有三條路：system call、硬體中斷、例外。三條路的最後都呼叫 signal_deliver。"
            "它先看 cs 的低兩位是不是 3：不是就表示 kernel 做到一半，直接返回；是的話才看 pending")
    for i, (a, b) in enumerate((("syscall_handler", "read、write、kill…"), ("irq_handler", "時鐘，每秒 100 次"), ("isr_handler", "copy-on-write 之後"))):
        y = 24 + i * 76
        f.labeled(20, y, 210, 56, a, sub=b, role="c", title_cls="s-mono")
        f.path(f"M230,{y + 28} L280,{y + 28} L280,128 L318,128")
    f.labeled(320, 96, 190, 64, "signal_deliver(r)", role="c", title_cls="s-mono")
    f.labeled(590, 24, 290, 56, "cs & 3 = 0：回 kernel", sub="做到一半，不處理", role=None, dashed=True)
    f.labeled(590, 100, 290, 56, "cs & 3 = 3，沒有 signal", sub="iret，照常回去", role="dev")
    f.labeled(590, 176, 290, 56, "cs & 3 = 3，有 signal", sub="結束，或先去跑處理函式", role="bios")
    f.path("M510,128 L550,128 L550,52 L588,52")
    f.line(510, 128, 588, 128)
    f.path("M510,128 L550,128 L550,204 L588,204")
    f.text(20, 280, "死迴圈的程式從不呼叫 kernel，但時鐘每 10 ms 會把它拉進來一次，所以走中間那一條。", "s-sm")
    return figure(f, "只有一扇門，所以只要在門口看。")


def f_fate():
    f = Fig("f-fate", 296, "四個 signal 與三種下場的對照。SIGINT、SIGPIPE、SIGTERM 三種都可以選：預設結束、忽略、呼叫自己的函式。SIGKILL 只有結束")
    heads = [(250, "SIG_DFL（預設）"), (470, "SIG_IGN"), (690, "自己的函式")]
    for x, t in heads:
        f.ctext(x + 95, 26, t, "s-head")
    rows = [("SIGINT 2", "Ctrl+C", "結束，130"), ("SIGPIPE 13", "寫到沒人讀的 pipe", "結束，141"), ("SIGTERM 15", "shell 的 kill", "結束，143"), ("SIGKILL 9", "一定要停", "結束，137")]
    for i, (n, w, c) in enumerate(rows):
        y = 40 + i * 58
        f.labeled(20, y, 210, 48, n, sub=w, role="bios", title_cls="s-key")
        f.labeled(250, y, 190, 48, c, role="c")
        if i < 3:
            f.labeled(470, y, 190, 48, "當作沒收到", role="dev")
            f.labeled(690, y, 190, 48, "跑完，回到原處", role="asm")
        else:
            f.labeled(470, y, 410, 48, "不准：signal(9, …) 回 -22", role=None, dashed=True)
    return figure(f, "結束碼是 128 + 號碼，看結束碼就知道是被哪一個停掉的。")


def f_wake():
    f = Fig("f-wake", 330, "睡著的行程怎麼處理。上面：能被打斷的睡法，cat 睡在讀鍵盤，signal 來了就從 wait queue 拿掉、醒來，read 回負 4，走到門口結束。"
            "下面：等 mutex 的不能被打斷，記著 pending 繼續睡，拿到鎖、做完、放掉，走到門口才結束")
    lane(f, 14, 130, "sleep_on_intr：讀鍵盤、pipe、sleep、wait")
    xs = [(30, 160, "睡在 wait queue", None, True), (216, 150, "signal：叫醒", "bios", False), (392, 180, "read 回 -4（EINTR）", "c", False), (598, 130, "走到門口", "c", False), (754, 126, "結束", "bios", False)]
    for i, (x, w, t, r, d) in enumerate(xs):
        f.labeled(x, 50, w, 48, t, role=r, dashed=d)
        if i:
            f.line(xs[i - 1][0] + xs[i - 1][1], 74, x - 2, 74)
    f.text(30, 128, "等的事不知道什麼時候來，也可能永遠不來，所以要讓它走。", "s-sm")
    lane(f, 158, 130, "sleep_on：等 mutex")
    xs = [(30, 160, "睡著等鎖", None, True), (216, 150, "signal：只記著", "bios", False), (392, 180, "拿到鎖，改完，放掉", "c", False), (598, 130, "走到門口", "c", False), (754, 126, "結束", "bios", False)]
    for i, (x, w, t, r, d) in enumerate(xs):
        f.labeled(x, 194, w, 48, t, role=r, dashed=d)
        if i:
            f.line(xs[i - 1][0] + xs[i - 1][1], 218, x - 2, 218)
    f.text(30, 272, "拿著鎖的人馬上就會放；中途走掉的話，FAT 可能改到一半。", "s-sm")
    f.text(20, 318, "兩種都不會在 kernel 中間被結束，都走到同一扇門。", "s-sm")
    return figure(f, "收到的時候在睡覺，要先讓它走得到門口。")


def f_trip():
    f = Fig("f-trip", 336, "處理函式的來回。主程式在迴圈裡被打斷，進 kernel；kernel 把現場抄到使用者堆疊、把 eip 換成 handler，iret 到 handler。"
            "handler 做完 ret 到 sig_return，它呼叫 sigreturn；kernel 把現場拿回來，iret 回到迴圈裡原本的地方")
    lane(f, 14, 130, "ring 3")
    lane(f, 186, 100, "ring 0")
    f.labeled(30, 52, 150, 56, "while (!calls)", sub="被打斷", role="dev", title_cls="s-mono")
    f.labeled(300, 52, 150, 56, "handler(2)", sub="calls++", role="asm", title_cls="s-mono")
    f.labeled(500, 52, 150, 56, "sig_return", sub="int 0x80", role="asm", title_cls="s-mono")
    f.labeled(730, 52, 150, 56, "while (!calls)", sub="接著跑", role="dev", title_cls="s-mono")
    f.labeled(160, 216, 200, 54, "signal_deliver", sub="抄出去、換 eip", role="c", title_cls="s-mono")
    f.labeled(590, 216, 200, 54, "signal_return", sub="拿回來、檢查", role="c", title_cls="s-mono")
    f.path("M105,108 L105,243 L158,243")
    f.path("M320,216 L320,150 L375,150 L375,110")
    f.line(450, 80, 498, 80)
    f.text(458, 72, "ret", "s-mono")
    f.path("M575,108 L575,150 L640,150 L640,214")
    f.path("M790,243 L805,243 L805,110")
    f.text(20, 318, "kernel 沒有「呼叫」處理函式：它改的是 iret 要回去的地方。所以處理函式從頭到尾都是 ring 3。", "s-sm")
    return figure(f, "進出 kernel 兩次。中間那一段，主程式完全不知道。")


def f_frame():
    f = Fig("f-frame", 372, "使用者堆疊上的框架。由高往低：主程式原本的堆疊、blocked、被打斷時的現場 struct regs 共 76 bytes、參數 sig、返回位址指到 sig_return。"
            "進入 handler 時 esp 指在返回位址；ret 之後 esp 指在 sig，這就是 sigreturn 找現場的起點")
    f.text(60, 26, "使用者的堆疊（上面是高位址）", "s-head")
    cells = [(40, 50, "主程式原本的資料", "", "dev"), (98, 38, "blocked", "", "bios"), (136, 88, "struct regs", "76 bytes：eip、esp、eax…", "c"), (224, 40, "sig = 2", "", "asm"), (264, 40, "sig_return 的位址", "", "asm")]
    for y, h, t, s, r in cells:
        f.labeled(60, y, 320, h, t, sub=s or None, role=r, title_cls="s-key")
    f.line(470, 94, 384, 94)
    f.text(480, 99, "被打斷時的 esp", "s-key")
    f.line(470, 284, 384, 284)
    f.text(480, 280, "進入 handler 時的 esp", "s-key")
    f.text(480, 300, "看起來就像有人 call handler(2)", "s-sm")
    f.line(470, 244, 384, 244)
    f.text(480, 240, "handler ret 之後的 esp", "s-key")
    f.text(480, 258, "sigreturn 從這裡往上拿", "s-sm")
    f.text(480, 160, "放在使用者改得到的地方，", "s-sm")
    f.text(480, 180, "所以拿回來的時候不能全信。", "s-sm")
    f.text(60, 344, "中間空幾個 byte：進入函式時 esp + 4 要是 16 的倍數，這是編譯器假設的。", "s-sm")
    return figure(f, "kernel 替使用者擺好一次函式呼叫，順便把書籤夾在下面。")


def f_forge():
    f = Fig("f-forge", 330, "sigreturn 對框架裡每一欄的處理。通用暫存器、eip、esp：照用，錯了只害到自己。cs、ss、ds：一律換成 ring 3 的值。"
            "eflags：只留運算旗標，IF 一定是 1，IOPL 一定是 0。blocked：不能擋 SIGKILL")
    f.ctext(150, 26, "框架裡寫的", "s-head")
    f.ctext(450, 26, "kernel 怎麼做", "s-head")
    f.ctext(750, 26, "照單全收的話", "s-head")
    rows = [("eax…edi、eip、esp", "照用", "指錯了，在 ring 3 自己 #PF", "dev", None),
            ("cs = 8，ss、ds = 0x10", "一律 0x1B 與 0x23", "使用者的程式在 ring 0 跑", "c", "bios"),
            ("eflags：IF = 0", "IF 一定 1", "沒有時鐘中斷，機器停住", "c", "bios"),
            ("eflags：IOPL = 3", "IOPL 一定 0", "ring 3 可以直接碰硬碟", "c", "bios"),
            ("blocked：全部擋", "SIGKILL 擋不了", "停不掉的程式", "c", "bios")]
    for i, (a, b, c, r1, r2) in enumerate(rows):
        y = 42 + i * 54
        f.labeled(20, y, 260, 44, a)
        f.labeled(320, y, 260, 44, b, role=r1, title_cls="s-key")
        f.labeled(620, y, 260, 44, c, role=r2, dashed=r2 is not None)
        f.line(280, y + 22, 318, y + 22)
    return figure(f, "規則只有一條：會讓權限變大的欄位，不從使用者那裡拿。")


def f_ctrl():
    f = Fig("f-ctrl", 316, "鍵盤送來 1D、2E、AE、9D 四個 scancode。IRQ1 先看是不是 Ctrl+C：1D 是 Ctrl 按下，記著，照樣放進緩衝區；2E 是 C，Ctrl 按著，所以送 signal、清掉緩衝區，自己不進去。"
            "之後的 AE、9D 是放開，進緩衝區。以前修飾鍵只在 keyboard_getchar 裡認，要有人來讀才會看到")
    for i, (t, s, r) in enumerate((("1D", "Ctrl 按下", None), ("2E", "C 按下", "bios"), ("AE", "C 放開", None), ("9D", "Ctrl 放開", None))):
        f.labeled(20 + i * 108, 30, 96, 52, t, sub=s, role=r, title_cls="s-key")
    f.line(224, 82, 224, 120)
    f.labeled(20, 122, 420, 52, "IRQ1：is_ctrl_c(sc)？", sub="自己記著 Ctrl 有沒有按住", role="c", title_cls="s-key")
    f.path("M440,136 L500,136 L500,56 L558,56")
    f.labeled(560, 24, 320, 64, "送 SIGINT 給前景那一組", sub="清掉緩衝區；這個 C 不是字元", role="bios")
    f.text(452, 128, "是", "s-key")
    f.path("M440,160 L558,160")
    f.text(452, 178, "不是", "s-key")
    f.labeled(560, 128, 320, 64, "64 格的緩衝區", sub="滿了就丟", role="c")
    f.line(720, 192, 720, 226)
    f.labeled(560, 228, 320, 52, "keyboard_getchar：翻成字元", sub="有人呼叫 read(0) 才會走到", role="dev")
    f.text(20, 250, "以前 Shift、Caps 只在右下角認。", "s-sm")
    f.text(20, 272, "死迴圈的程式不讀鍵盤，永遠走不到那裡，", "s-sm")
    f.text(20, 294, "所以 Ctrl 要在 IRQ1 就認出來。", "s-sm")
    return figure(f, "判斷排在「滿了就丟」之前：卡住的程式不讀鍵盤，緩衝區可能早就滿了。")


def f_group():
    f = Fig("f-group", 330, "三個 process group。shell 自己一組，pgid 69。cat 與 wc 是同一條管線，一組，pgid 77，現在是前景。以前留下的孤兒 loop 在 pgid 75 那一組。"
            "Ctrl+C 送給前景那一組的每一個；另外兩組收不到")
    f.labeled(20, 24, 150, 56, "Ctrl+C", sub="IRQ1", role="bios", title_cls="s-key")
    f.labeled(300, 24, 250, 56, "foreground = 77", sub="kernel 裡的一個變數", role="c", title_cls="s-mono")
    f.line(170, 52, 298, 52)
    boxes = [(20, 240, "pgid 69", None), (300, 330, "pgid 77（前景）", "bios"), (670, 210, "pgid 75", None)]
    for x, w, t, r in boxes:
        f.raw(f'<rect class="s-box{" r-" + r if r else ""}" x="{x}" y="130" width="{w}" height="136" rx="8" fill-opacity="0.18" stroke-dasharray="5 4"/>')
        f.text(x + 12, 152, t, "s-head")
    f.labeled(40, 172, 200, 70, "SHELL.ELF", sub="pid 69，睡在 wait", role="dev", title_cls="s-key")
    f.labeled(316, 172, 140, 70, "cat", sub="pid 77", role="dev", title_cls="s-key")
    f.labeled(474, 172, 140, 70, "wc", sub="pid 78", role="dev", title_cls="s-key")
    f.labeled(690, 172, 170, 70, "loop（孤兒）", sub="pid 76", role="dev", title_cls="s-key")
    f.path("M446,80 L446,170")
    f.path("M530,80 L530,170")
    f.text(20, 304, "管線整條一起停，shell 不會跟著死。孤兒不在前景，要用 kill 76。", "s-sm")
    return figure(f, "pgid 就是這一組第一個行程的 pid。")


def f_fg():
    f = Fig("f-fg", 300, "執行一行指令時前景怎麼換。shell 是前景，等人打字；fork 之後父子兩邊都呼叫 setpgid，shell 呼叫 tcsetpgrp 把前景交給管線；"
            "wait 收完每一段之後，shell 把前景換回自己")
    lane(f, 14, 80, "前景是誰")
    f.labeled(30, 42, 250, 40, "shell", role="dev")
    f.labeled(290, 42, 330, 40, "管線那一組", role="bios")
    f.labeled(630, 42, 250, 40, "shell", role="dev")
    lane(f, 108, 76, "shell")
    for x, w, t in ((30, 130, "讀一行"), (170, 110, "fork"), (290, 190, "setpgid、tcsetpgrp"), (490, 130, "wait"), (630, 250, "tcsetpgrp(自己)")):
        f.labeled(x, 134, w, 40, t, role="c", title_cls="s-key")
    lane(f, 198, 62, "子行程")
    f.labeled(200, 212, 180, 40, "SIG_DFL、setpgid", role="asm", title_cls="s-key")
    f.labeled(390, 212, 230, 40, "exec，開始跑", role="asm", title_cls="s-key")
    f.line(225, 174, 225, 210)
    f.text(20, 286, "setpgid 父子兩邊都做：不知道誰先跑，而 Ctrl+C 可能在任何一刻來。", "s-sm")
    return figure(f, "最後那一格最容易忘：忘了的話，之後的 Ctrl+C 送給已經不在的那一組。")


FIGS = [f_split, f_door, f_fate, f_wake, f_trip, f_frame, f_forge, f_ctrl, f_group, f_fg]

if __name__ == "__main__":
    figs = {fn.__name__.replace("_", "-"): fn() for fn in FIGS}
    if len(sys.argv) > 1:
        print(figs[sys.argv[1]])
    else:
        inject(BODY, figs)
