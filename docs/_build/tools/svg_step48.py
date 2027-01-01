#!/usr/bin/env python3
"""寫作用：產生 Step 48 章裡的機制圖，寫進 docs/_build/src/step48.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step48.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step48.py f-door     # 只印一張

這一章的顏色：紫（c）= kernel 裡的，綠（dev）= 客人與線上，藍綠（asm）= 伺服器的行程，橘（bios）= 出錯或不理；沒有顏色 = 說明。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step48.body.html"


def f_door():
    f = Fig("f-door", 320, "聽的 socket 只有一個 port。客人的 SYN 來了，kernel 開一條新的連線、做完握手、排進佇列；accept 領走最前面的一條，變成一個新的 fd")
    f.text(20, 26, "客人", "s-head")
    for i, t in enumerate(("客人 A", "客人 B", "客人 C")):
        f.labeled(20, 44 + i * 62, 110, 40, t, role="dev")
        f.line(132, 64 + i * 62, 208, 64 + i * 62)
    f.ctext(170, 54, "SYN", "s-mono")
    f.text(210, 26, "kernel：還沒有人領的連線", "s-head")
    f.labeled(210, 44, 210, 40, "ESTABLISHED", sub="從 A 來", role="c")
    f.labeled(210, 106, 210, 40, "ESTABLISHED", sub="從 B 來", role="c")
    f.labeled(210, 168, 210, 40, "SYN_RCVD", sub="C 的握手還沒做完", role="c", dashed=True)
    f.line(422, 64, 548, 64)
    f.ctext(484, 54, "accept", "s-mono")
    f.text(550, 26, "HTTPD 的 fd", "s-head")
    f.labeled(550, 106, 320, 40, "fd 3", sub="聽的：只有 port 80，不能讀寫", role="asm")
    f.labeled(550, 44, 320, 40, "fd 4", sub="A 的這一條：能讀、能寫", role="asm")
    f.text(20, 244, "握手全部由 kernel 做完，程式在忙別的也沒關係。佇列滿了，新的 SYN 就當作沒看到，客人過一秒會再送。", "s-sm")
    f.text(20, 266, "fd 3 從頭到尾都在。accept 幾次，就多幾個 fd，每一個是一位客人。", "s-sm")
    f.text(20, 288, "三條連線在我們這邊的 port 都是 80。靠四個號碼分辨，不會弄混（Step 44）。", "s-sm")
    return figure(f, "虛線的還不能領。它一樣佔一個位子，因為它一樣用掉了記憶體。")


def f_fork():
    f = Fig("f-fork", 330, "fork 兩次：HTTPD fork 出中間那個，中間那個再 fork 出孫子就結束；HTTPD 馬上收掉中間那個，關掉客人的 fd，回去 accept。孫子服務客人，結束後由 pid 0 收")
    f.text(20, 26, "時間往右", "s-head")
    rows = (("HTTPD", 60), ("中間那個", 150), ("孫子", 240))
    for name, y in rows:
        f.text(20, y + 5, name, "s-key")
    f.labeled(120, 40, 100, 38, "accept", role="asm")
    f.labeled(232, 40, 86, 38, "fork", role="asm")
    f.labeled(330, 40, 190, 38, "wait 中間那個", role="asm")
    f.labeled(532, 40, 110, 38, "close(fd)", role="asm")
    f.labeled(654, 40, 216, 38, "accept 下一個", role="asm")
    f.line(276, 80, 276, 128)
    f.labeled(240, 130, 86, 38, "fork", role="c")
    f.labeled(338, 130, 86, 38, "exit", role="bios")
    f.line(424, 142, 470, 80)
    f.line(284, 170, 284, 218)
    f.labeled(248, 220, 150, 38, "close(門)", role="dev")
    f.labeled(410, 220, 330, 38, "讀要求、送檔案", role="dev")
    f.labeled(752, 220, 118, 38, "exit", role="bios")
    f.text(20, 290, "中間那個一結束，孫子就沒有爸爸了，變成孤兒。孤兒結束的時候由 pid 0 收（Step 20），HTTPD 不用管。", "s-sm")
    f.text(20, 312, "HTTPD 等的只是「再 fork 一次」那一下子，不是等客人看完。", "s-sm")
    return figure(f, "兩個 close 都不能少：一邊放掉客人，一邊放掉門。")


def f_percent():
    f = Fig("f-percent", 210, "/%2e%2e/NOTES.TXT：先檢查再解碼，檢查的時候看不到兩個點；先解碼再檢查，才看得到")
    f.text(20, 26, "先檢查，再把 %2e 變回來", "s-head")
    f.labeled(20, 42, 210, 40, "/%2e%2e/NOTES.TXT", title_cls="s-mono")
    f.line(232, 62, 288, 62)
    f.labeled(290, 42, 170, 40, "有沒有 .. ？沒有", role="bios")
    f.line(462, 62, 518, 62)
    f.labeled(520, 42, 150, 40, "/../NOTES.TXT", title_cls="s-mono", role="bios")
    f.line(672, 62, 708, 62)
    f.labeled(710, 42, 160, 40, "走出去了", role="bios")
    f.text(20, 122, "先變回來，再檢查", "s-head")
    f.labeled(20, 138, 210, 40, "/%2e%2e/NOTES.TXT", title_cls="s-mono")
    f.line(232, 158, 288, 158)
    f.labeled(290, 138, 170, 40, "/../NOTES.TXT", title_cls="s-mono", role="asm")
    f.line(462, 158, 518, 158)
    f.labeled(520, 138, 150, 40, "有沒有 .. ？有", role="asm")
    f.line(672, 158, 708, 158)
    f.labeled(710, 138, 160, 40, "404", role="asm")
    return figure(f, "規矩是：檢查的，要是最後真的拿去用的那一份。")


def f_road():
    f = Fig("f-road", 300, "瀏覽器的一個要求經過主機的 8080、QEMU、e1000、netd、TCP、HTTPD、FAT12 到硬碟，再原路回去")
    f.text(20, 26, "主機", "s-head")
    f.labeled(20, 42, 150, 46, "瀏覽器", sub="127.0.0.1:8080", role="dev")
    f.line(172, 65, 218, 65)
    f.labeled(220, 42, 190, 46, "QEMU", sub="8080 → 客機的 80", role="dev")
    f.line(250, 90, 128, 128)
    f.text(20, 118, "myVibeOS", "s-head")
    steps = (("e1000", "中斷", "c"), ("netd", "IP、TCP", "c"), ("佇列", "等 accept", "c"), ("HTTPD", "fork 一個", "asm"), ("FAT12", "照路徑找", "c"), ("硬碟", "一次一個磁區", "dev"))
    for i, (a, b, role) in enumerate(steps):
        x = 20 + i * 145
        f.labeled(x, 130, 122, 50, a, sub=b, role=role)
        if i < 5:
            f.line(x + 124, 155, x + 143, 155)
    for i, s in enumerate(("Step 29", "30、44", "48", "26、48", "16、38", "22")):
        f.ctext(81 + i * 145, 204, s, "s-sm")
    f.text(20, 244, "回去的路一樣：檔案的 byte 寫進 socket，放進傳送環，切成封包，從 e1000 出去，掉了再送。", "s-sm")
    f.text(20, 266, "主機的 8080 只開給主機自己，區域網路上的別人連不進來。", "s-sm")
    return figure(f, "框下面的數字是哪一個 step 做的。")


ALL = {"f-door": f_door, "f-fork": f_fork, "f-percent": f_percent, "f-road": f_road}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
