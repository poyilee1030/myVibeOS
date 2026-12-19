#!/usr/bin/env python3
"""寫作用：產生 Step 8 章裡座標多、要一起算的兩張圖（鍵盤位置圖、環狀緩衝區），印到 stdout，
貼進 docs/_build/src/step08.body.html。改版面時改這裡重跑，不要手改座標。

用法：python3 docs/_build/tools/svg_step08.py keyboard|ring
"""
import math
import sys

# ---------------------------------------------------------------- 鍵盤：每個鍵標 set 1 的 make code
ROWS = [
    # (列首的縮排, [(鍵帽, scancode, 寬度倍數), ...])
    (0, [("`", 0x29, 1)] + [(c, 0x02 + i, 1) for i, c in enumerate("1234567890")] +
        [("-", 0x0C, 1), ("=", 0x0D, 1), ("Bksp", 0x0E, 1.6)]),
    (0, [("Tab", 0x0F, 1.4)] + [(c, 0x10 + i, 1) for i, c in enumerate("QWERTYUIOP")] +
        [("[", 0x1A, 1), ("]", 0x1B, 1)]),
    (0, [("Caps", 0x3A, 1.7)] + [(c, 0x1E + i, 1) for i, c in enumerate("ASDFGHJKL")] +
        [(";", 0x27, 1), ("'", 0x28, 1), ("Enter", 0x1C, 1.7)]),
    (0, [("Shift", 0x2A, 2.2)] + [(c, 0x2C + i, 1) for i, c in enumerate("ZXCVBNM")] +
        [(",", 0x33, 1), (".", 0x34, 1), ("/", 0x35, 1), ("Shift", 0x36, 2.2)]),
    (0, [("Ctrl", 0x1D, 1.5), ("Alt", 0x38, 1.3), ("Space", 0x39, 6.0)]),
]
MODS = {0x2A, 0x36, 0x3A, 0x1D, 0x38}


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def keyboard():
    U, H, GAP, X0, Y0 = 50, 44, 6, 40, 40
    out = ['<svg viewBox="0 0 900 352" role="img" aria-label="美式鍵盤上每個鍵的 set 1 make code：'
           '第二排 Q 到 P 是 0x10 到 0x19，第三排 A 到 L 是 0x1E 到 0x26，第四排 Z 到 M 是 0x2C 到 0x32；'
           'H 是 0x23；Shift 是 0x2A 與 0x36，Caps Lock 是 0x3A。號碼照鍵的位置排，和字母順序無關">']
    for r, (indent, keys) in enumerate(ROWS):
        x = X0 + indent
        y = Y0 + r * (H + GAP)
        for cap, sc, w in keys:
            wpx = U * w + GAP * (w - 1)
            cls = "s-box r-dev"
            if sc in MODS:
                cls = "s-box r-cpu"
            hot = sc == 0x23
            if 0x10 <= sc <= 0x19:
                cls = "s-box r-c"
            out.append(f'<rect class="{cls}" x="{x:.0f}" y="{y}" width="{wpx:.0f}" height="{H}" rx="5"'
                       + (' stroke-width="3"' if hot else '') + '/>')
            cx = x + wpx / 2
            out.append(f'<text class="s-lbl" x="{cx:.0f}" y="{y + 19}" text-anchor="middle">{esc(cap)}</text>')
            out.append(f'<text class="{"s-key" if hot else "s-mono"}" x="{cx:.0f}" y="{y + 36}" '
                       f'text-anchor="middle">{sc:02x}</text>')
            x += wpx + GAP
    yl = Y0 + 5 * (H + GAP) + 12
    out.append(f'<rect class="s-box r-c" x="40" y="{yl}" width="18" height="14" rx="3"/>')
    out.append(f'<text class="s-sm" x="66" y="{yl + 12}">第二排連號 0x10–0x19：號碼跟著位置走，不是字母順序</text>')
    out.append(f'<rect class="s-box r-cpu" x="470" y="{yl}" width="18" height="14" rx="3"/>')
    out.append(f'<text class="s-sm" x="496" y="{yl + 12}">修飾鍵：表裡是 0，translate 另外處理</text>')
    out.append(f'<text class="s-sm" x="40" y="{yl + 36}">粗框的 H = 0x23：shift-h 送出的第二個 byte。'
               '同一顆 H 鍵，按著 Shift 也還是 0x23，大小寫由驅動決定</text>')
    out.append("</svg>")
    return "\n".join(out)


# ---------------------------------------------------------------- 環狀緩衝區（畫成 16 格示意）
def ring():
    N, CX, CY, R1, R2 = 16, 220, 175, 135, 90
    tail, head = 3, 9           # 示意：第 3–8 格有資料
    out = ['<svg viewBox="0 0 900 360" role="img" aria-label="環狀緩衝區示意（畫成 16 格，實際 64 格）：'
           'tail 指向下一個要讀的格子、head 指向下一個要寫的格子，兩者之間是還沒讀的 scancode。'
           'IRQ1 寫在 head 然後 head 加 1；主迴圈讀 tail 然後 tail 加 1；head 減 tail 是個數，'
           '等於 64 就滿了，新的 scancode 丟掉並計數">']
    out.append('<defs><marker id="s8r-ar" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" '
               'orient="auto"><path d="M0,0 L10,5 L0,10 z" fill="var(--muted)"/></marker></defs>')
    for i in range(N):
        a0 = 2 * math.pi * i / N - math.pi / 2
        a1 = 2 * math.pi * (i + 1) / N - math.pi / 2
        pts = [(CX + R1 * math.cos(a0), CY + R1 * math.sin(a0)), (CX + R1 * math.cos(a1), CY + R1 * math.sin(a1)),
               (CX + R2 * math.cos(a1), CY + R2 * math.sin(a1)), (CX + R2 * math.cos(a0), CY + R2 * math.sin(a0))]
        d = (f"M{pts[0][0]:.1f},{pts[0][1]:.1f} A{R1},{R1} 0 0 1 {pts[1][0]:.1f},{pts[1][1]:.1f} "
             f"L{pts[2][0]:.1f},{pts[2][1]:.1f} A{R2},{R2} 0 0 0 {pts[3][0]:.1f},{pts[3][1]:.1f} z")
        filled = tail <= i < head
        out.append(f'<path class="s-box {"r-c" if filled else "r-host"}" d="{d}"'
                   + (' fill-opacity="1"' if filled else ' fill-opacity="0.35"') + '/>')
        am = (a0 + a1) / 2
        rm = (R1 + R2) / 2
        out.append(f'<text class="s-mono" x="{CX + rm * math.cos(am):.1f}" y="{CY + rm * math.sin(am) + 4:.1f}" '
                   f'text-anchor="middle">{i}</text>')
    sample = ["2a", "23", "a3", "aa", "12", "92"]
    for k, i in enumerate(range(tail, head)):
        am = 2 * math.pi * (i + 0.5) / N - math.pi / 2
        out.append(f'<text class="s-key" x="{CX + (R1 + 18) * math.cos(am):.1f}" '
                   f'y="{CY + (R1 + 18) * math.sin(am) + 4:.1f}" text-anchor="middle">{sample[k]}</text>')
    for name, i, cls in (("tail", tail, "r-c"), ("head", head, "r-dev")):
        a = 2 * math.pi * (i + 0.5) / N - math.pi / 2      # 指向那一格的中間
        x1, y1 = CX + (R2 - 4) * math.cos(a), CY + (R2 - 4) * math.sin(a)
        x0, y0 = CX + 40 * math.cos(a), CY + 40 * math.sin(a)
        out.append(f'<line x1="{x0:.1f}" y1="{y0:.1f}" x2="{x1:.1f}" y2="{y1:.1f}" stroke="var(--amber)" '
                   f'stroke-width="1.5" marker-end="url(#s8r-ar)"/>')
        tx, ty = CX + 28 * math.cos(a), CY + 28 * math.sin(a) + 4
        out.append(f'<text class="s-head" x="{tx:.1f}" y="{ty:.1f}" text-anchor="middle">{name}</text>')
    # 右邊：兩個角色與三條規則
    out.append('<rect class="s-box r-dev" x="440" y="30" width="430" height="74" rx="6"/>')
    out.append('<text class="s-lbl" x="456" y="54">IRQ1 handler（生產者，在中斷裡）</text>')
    out.append('<text class="s-sm" x="456" y="76">buf[head &amp; 63] = sc;　然後 head++</text>')
    out.append('<text class="s-sm" x="456" y="94">只改 head，永遠不碰 tail</text>')
    out.append('<rect class="s-box r-c" x="440" y="118" width="430" height="74" rx="6"/>')
    out.append('<text class="s-lbl" x="456" y="142">keyboard_getchar（消費者，在主迴圈）</text>')
    out.append('<text class="s-sm" x="456" y="164">sc = buf[tail &amp; 63];　然後 tail++</text>')
    out.append('<text class="s-sm" x="456" y="182">只改 tail，永遠不碰 head</text>')
    out.append('<text class="s-head" x="440" y="228">三條算式</text>')
    out.append('<text class="s-key" x="440" y="254">head − tail</text>')
    out.append('<text class="s-sm" x="560" y="254">緩衝區裡的個數（無號數，繞回也對）</text>')
    out.append('<text class="s-key" x="440" y="280">head &amp; 63</text>')
    out.append('<text class="s-sm" x="560" y="280">陣列位置：64 是 2 的次方，&amp; 63 = % 64</text>')
    out.append('<text class="s-key" x="440" y="306">head − tail ≥ 64</text>')
    out.append('<text class="s-sm" x="580" y="306">滿了：丟掉新的，dropped++</text>')
    out.append('<text class="s-sm" x="220" y="345" text-anchor="middle">示意：畫成 16 格，實際是 64 格</text>')
    out.append("</svg>")
    return "\n".join(out)


if __name__ == "__main__":
    print({"keyboard": keyboard, "ring": ring}[sys.argv[1]]())
