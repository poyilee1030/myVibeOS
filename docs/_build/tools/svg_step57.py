#!/usr/bin/env python3
"""寫作用：產生 Step 57 章裡的機制圖，寫進 docs/_build/src/step57.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step57.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step57.py f-ansi     # 只印一張

這一章的顏色：藍綠（asm）= 程式，紫（c）= kernel，綠（dev）= 畫面與硬碟，橘（bios）= 出問題的。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step57.body.html"


def f_ansi():
    f = Fig("f-ansi", 250, "三個狀態：平常、剛收到 ESC、收到 ESC 左中括號。平常收到 ESC 進到第二個，收到左中括號進到第三個，收數字留在第三個，收到字母就做事並回到平常")
    f.labeled(30, 90, 180, 70, "0：平常", sub="字照印", role="dev")
    f.labeled(350, 90, 180, 70, "1：剛收到 ESC", sub="什麼都不印", role="c")
    f.labeled(670, 90, 200, 70, "2：收到 ESC [", sub="收數字，記在 p[0]、p[1]", role="c")
    f.line(212, 115, 346, 115)
    f.text(262, 105, "27", "s-mono")
    f.line(532, 115, 666, 115)
    f.text(590, 105, "[", "s-mono")
    f.out.append('<path d="M 770 88 C 770 40, 120 40, 120 86" fill="none" stroke="var(--muted)" stroke-width="1.5" marker-end="url(#f-ansi-ar)"/>')
    f.text(360, 40, "字母（H、K、J、m）：做這件事，回到平常", "s-sm")
    f.out.append('<path d="M 440 162 C 440 210, 120 210, 120 164" fill="none" stroke="var(--muted)" stroke-width="1.5" stroke-dasharray="4 3" marker-end="url(#f-ansi-ar)"/>')
    f.text(190, 222, "不是 [，或來了換行：這一串不算", "s-sm")
    f.text(690, 190, "又來一個 27：回到 1，重新開始", "s-sm")
    return figure(f, "一次收一個 byte，靠一個數字記得收到哪裡。")


def f_keys():
    f = Fig("f-keys", 220, "按向上鍵：鍵盤送 E0 與 48 兩個掃描碼，查表得到三個 byte，第一個馬上給，後面兩個留在 rest 裡等下一次拿")
    f.labeled(20, 70, 150, 64, "鍵盤", sub="E0 48", role="dev")
    f.labeled(250, 70, 190, 64, "key_text", sub="查表：ESC [ A", role="c")
    f.labeled(540, 30, 130, 50, "27", sub="這一次就給", role="c")
    f.labeled(540, 110, 130, 50, "[  A", sub="留在 rest", role="c")
    f.labeled(760, 70, 120, 64, "read", sub="3 個 byte", role="asm")
    f.line(172, 102, 246, 102)
    f.line(442, 92, 536, 58)
    f.line(442, 112, 536, 134)
    f.line(672, 58, 756, 88)
    f.line(672, 134, 756, 116)
    f.text(20, 200, "rest 裡還有東西的時候，poll 要說「有」；Ctrl＋C 要把它一起清掉。", "s-sm")
    return figure(f, "一個鍵變成三個 byte，介面還是一次一個。")


def f_lines():
    f = Fig("f-lines", 270, "檔案 int a; 換行 換行 b 換行，切成四列：int a;、空的、b、空的。表裡每一格指到自己的一塊記憶體，長度 0 的不用記憶體。接回去是每兩列中間放一個換行")
    f.text(20, 26, "檔案", "s-head")
    x = 20
    for s in ("i", "n", "t", "␣", "a", ";", "\\n", "\\n", "b", "\\n"):
        nl = s == "\\n"
        f.labeled(x, 40, 34, 34, s, role="bios" if nl else "dev", title_cls="s-mono")
        x += 38
    f.text(20, 112, "lines", "s-head")
    rows = (("int a;", "6"), (None, "0"), ("b", "1"), (None, "0"))
    for i, (s, n) in enumerate(rows):
        y = 126 + i * 34
        f.labeled(20, y, 150, 28, f"第 {i + 1} 列：{n} bytes", role="asm")
        if s:
            f.line(172, y + 14, 236, y + 14)
            f.labeled(240, y, 110, 28, s, role="c", title_cls="s-mono")
        else:
            f.text(240, y + 19, "空的，不用記憶體", "s-sm")
    f.text(480, 112, "接回去", "s-head")
    f.text(480, 144, "第 1 列 ＋ \\n ＋ 第 2 列 ＋ \\n ＋ 第 3 列 ＋ \\n ＋ 第 4 列", "s-sm")
    f.text(480, 174, "四列，中間三個換行，和檔案裡的三個一樣多。", "s-sm")
    f.text(480, 204, "最後那個空的列，就是檔尾的換行。", "s-sm")
    return figure(f, "換行不存在任何一列裡，它是列和列的中間。")


def f_save():
    f = Fig("f-save", 300, "rename 之前：NOTES.TXT 的目錄項指到舊內容，E12.TMP 指到新內容。rename 之後：NOTES.TXT 指到新內容，E12.TMP 標成刪除，舊內容的 cluster 還回去")
    for x0, title, a, b in ((20, "rename 之前", "NOTES.TXT", "E12.TMP"), (480, "rename 之後", "NOTES.TXT", "（刪除）")):
        f.text(x0, 26, title, "s-head")
        f.labeled(x0, 50, 150, 50, a, sub="目錄項", role="dev")
        f.labeled(x0, 150, 150, 50, b, sub="目錄項", role="dev", dashed=b != "E12.TMP", faint=b != "E12.TMP")
    f.labeled(260, 50, 150, 50, "舊的內容", sub="一串 cluster", role="c")
    f.labeled(260, 150, 150, 50, "新的內容", sub="一串 cluster", role="asm")
    f.line(172, 75, 256, 75)
    f.line(172, 175, 256, 175)
    f.labeled(730, 50, 150, 50, "空的", sub="還回去了", role="c", dashed=True, faint=True)
    f.labeled(730, 150, 150, 50, "新的內容", sub="一個 byte 都沒有搬", role="asm")
    f.line(632, 80, 726, 168)
    f.text(20, 250, "寫新內容的時候只碰到下面那一格。碰到 NOTES.TXT 的只有最後這一步，而且整步在日誌的同一批裡。", "s-sm")
    f.text(20, 276, "所以任何時候斷電，NOTES.TXT 不是左邊的樣子，就是右邊的樣子。", "s-sm")
    return figure(f, "換過去只改兩格目錄項，內容不用搬。")


ALL = {"f-ansi": f_ansi, "f-keys": f_keys, "f-lines": f_lines, "f-save": f_save}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
