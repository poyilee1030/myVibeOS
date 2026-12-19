#!/usr/bin/env python3
"""寫作用：產生 Step 9 章裡座標多的兩張圖（實體位址地圖、bitmap 初始化三步），印到 stdout，
貼進 docs/_build/src/step09.body.html。改版面時改這裡重跑，不要手改座標。

用法：python3 docs/_build/tools/svg_step09.py physmap|init
"""
import sys


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


# ---------------------------------------------------------------- 實體位址地圖（不照比例）
# (起, 迄, 標籤, 種類)：種類 u=usable、r=reserved、g=地圖上沒寫的洞；由高位址往低位址畫
LEFT = [
    ("0xfffc0000", "0xffffffff", "[5] reserved：BIOS ROM 的映射", "r", 30),
    ("0x08000000", "0xfffbffff", "（沒寫）沒有 RAM：給裝置用的位址", "g", 46),
    ("0x07fe0000", "0x07ffffff", "[4] reserved：SeaBIOS 留給 ACPI 等", "r", 30),
    ("0x00100000", "0x07fdffff", "[3] usable：配置器的 32480 格", "u", 96),
    ("0x000f0000", "0x000fffff", "[2] reserved：BIOS", "r", 26),
    ("0x000a0000", "0x000effff", "（沒寫）VGA 記憶體、選用 ROM", "g", 26),
    ("0x0009fc00", "0x0009ffff", "[1] reserved：EBDA", "r", 22),
    ("0x00000000", "0x0009fbff", "[0] usable：約 639 KB", "u", 50),
]
# 第一個 1 MB 裡面放了什麼（由高往低）
RIGHT = [
    ("0xF0000", "BIOS ROM", "r"),
    ("0xB8000", "VGA 文字畫面", "r"),
    ("0xA0000", "VGA 記憶體開始", "r"),
    ("0x9FC00", "EBDA（BIOS 擴充資料）", "r"),
    ("0x90000", "堆疊頂（往下長）", "c"),
    ("0x0B000", "PMM 的 bitmap（4092 bytes）", "c"),
    ("0x07E00", "stage2 + C kernel（到 0xAEF0）", "c"),
    ("0x07C00", "Stage 1（MBR）", "a"),
    ("0x00500", "E820 地圖（我們放的）", "a"),
    ("0x00000", "IVT 與 BIOS Data Area", "r"),
]


def physmap():
    cls = {"u": "s-box r-c", "r": "s-box r-bios", "g": "s-box"}
    out = ['<svg viewBox="0 0 900 420" role="img" aria-label="QEMU 128 MiB 的實體位址地圖（不照比例）。'
           '左邊是 E820 的七筆加上地圖沒寫到的洞：0 到 0x9fbff usable、0x9fc00 起 EBDA、0xa0000 到 0xeffff 沒寫、'
           '0xf0000 起 BIOS、1 MB 到 0x07fdffff usable、0x07fe0000 起保留、0x08000000 以上沒有 RAM、最高 256 KB 是 BIOS ROM。'
           '右邊放大第一個 1 MB：IVT 與 BDA、0x500 的 E820 地圖、0x7C00 的 MBR、0x7E00 起的 kernel、0xB000 的 bitmap、'
           '0x90000 的堆疊、EBDA、VGA、BIOS ROM；整個 1 MB 都不交給配置器">']
    y = 30
    out.append('<text class="s-head" x="20" y="20">E820 的七筆（加上沒寫到的洞，不照比例）</text>')
    for lo, hi, label, kind, h in LEFT:
        dash = ' stroke-dasharray="4 3"' if kind == "g" else ""
        out.append(f'<rect class="{cls[kind]}" x="120" y="{y}" width="300" height="{h}"{dash}/>')
        out.append(f'<text class="s-sm" x="270" y="{y + h / 2 + 4:.0f}" text-anchor="middle">{esc(label)}</text>')
        out.append(f'<text class="s-mono" x="112" y="{y + h - 3}" text-anchor="end">{lo}</text>')
        y += h
    out.append(f'<text class="s-mono" x="112" y="{30 + 10}" text-anchor="end">0xffffffff</text>')
    # 第一個 1 MB 的括號（[0] 到 [2] 四塊）
    top1 = 30 + sum(h for *_, h in LEFT[:4])
    bot1 = y
    out.append(f'<path d="M426,{top1} h10 V{bot1} h-10" fill="none" stroke="var(--amber)" stroke-width="1.5"/>')
    out.append(f'<text class="s-key" x="442" y="{(top1 + bot1) / 2 - 4:.0f}">第一個 1 MB</text>')
    out.append(f'<text class="s-sm" x="442" y="{(top1 + bot1) / 2 + 14:.0f}">整塊保留</text>')
    # 右邊放大
    out.append('<text class="s-head" x="560" y="20">放大：第一個 1 MB 裡有什麼</text>')
    rc = {"r": "s-box r-bios", "c": "s-box r-c", "a": "s-box r-asm"}
    ry = 30
    rh = 36
    for addr, label, kind in RIGHT:
        out.append(f'<rect class="{rc[kind]}" x="640" y="{ry}" width="240" height="{rh - 4}" rx="3"/>')
        out.append(f'<text class="s-sm" x="760" y="{ry + 20}" text-anchor="middle">{esc(label)}</text>')
        out.append(f'<text class="s-mono" x="632" y="{ry + rh - 8}" text-anchor="end">{addr}</text>')
        ry += rh
    out.append(f'<line x1="436" y1="{top1}" x2="636" y2="30" stroke="var(--hair)" stroke-dasharray="3 3"/>')
    out.append(f'<line x1="436" y1="{bot1}" x2="636" y2="{ry - 4}" stroke="var(--hair)" stroke-dasharray="3 3"/>')
    out.append(f'<text class="s-sm" x="20" y="{bot1 + 22}">E820 把 0–0x9fbff 報成 usable，</text>')
    out.append(f'<text class="s-sm" x="20" y="{bot1 + 40}">但 kernel、堆疊、bitmap 都在那裡面</text>')
    out.append("</svg>")
    return "\n".join(out)


# ---------------------------------------------------------------- bitmap 初始化三步（用 frame 0–383 的示意）
def init():
    N = 48                      # 畫 48 格，每格代表 8 個頁框（示意）
    W = 14
    X0 = 150
    rows = [
        ("③ 全部填 1", lambda i: 1),
        ("④ usable 清成 0", lambda i: 0 if (i < 20 or i >= 32) else 1),   # [0] 0–0x9f000、洞、[3] 1 MB 起
        ("⑤ 1 MB 標回 1", lambda i: 0 if i >= 32 else 1),
    ]
    out = ['<svg viewBox="0 0 900 270" role="img" aria-label="bitmap 初始化三步的示意（一格代表 8 個頁框）：'
           '第三步全部填 1；第四步把 E820 的 usable 範圍清成 0，低位址 0 到 0x9f000 與 1 MB 以上變成 0，'
           '中間的 VGA 與 BIOS 洞仍是 1；第五步把第一個 1 MB 再標回 1，只剩 1 MB 以上是 0">']
    for r, (label, f) in enumerate(rows):
        y = 40 + r * 60
        out.append(f'<text class="s-lbl" x="20" y="{y + 18}">{esc(label)}</text>')
        for i in range(N):
            v = f(i)
            klass = "s-box r-bios" if v else "s-box r-c"
            op = ' fill-opacity="0.35"' if not v else ''
            out.append(f'<rect class="{klass}" x="{X0 + i * W}" y="{y}" width="{W - 2}" height="26"{op}/>')
        out.append(f'<text class="s-mono" x="{X0 + N * W + 8}" y="{y + 18}">{sum(1 for i in range(N) if f(i) == 0)} 格空</text>')
    # 位址刻度
    for i, lab in ((0, "0"), (20, "0x9f000"), (32, "1 MB")):
        x = X0 + i * W
        out.append(f'<line class="axis" x1="{x}" y1="212" x2="{x}" y2="222"/>')
        out.append(f'<text class="s-mono" x="{x}" y="236" text-anchor="middle">{lab}</text>')
    out.append(f'<text class="s-mono" x="{X0 + N * W}" y="236" text-anchor="end">（往上到 0x07fe0000）</text>')
    out.append('<rect class="s-box r-bios" x="150" y="248" width="13" height="13"/>')
    out.append('<text class="s-sm" x="170" y="259">1 = 用掉或不能用</text>')
    out.append('<rect class="s-box r-c" x="320" y="248" width="13" height="13" fill-opacity="0.35"/>')
    out.append('<text class="s-sm" x="340" y="259">0 = 空著，可以配</text>')
    out.append('<text class="s-sm" x="480" y="259">示意：一格代表 8 個頁框，只畫到 1 MB 之後一小段</text>')
    out.append("</svg>")
    return "\n".join(out)


if __name__ == "__main__":
    print({"physmap": physmap, "init": init}[sys.argv[1]]())
