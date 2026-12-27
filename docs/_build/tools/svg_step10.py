#!/usr/bin/env python3
"""寫作用：產生 Step 10 章裡座標多的四張圖，印到 stdout，貼進 docs/_build/src/step10.body.html。
改版面時改這裡重跑，不要手改座標。

用法：python3 docs/_build/tools/svg_step10.py split|entry|space|size
"""
import sys


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


# ---------------------------------------------------------------- 虛擬位址拆成 10 / 10 / 12
GROUPS = [(31, 22, "r-asm", "目錄索引（10 bits）"), (21, 12, "r-c", "表索引（10 bits）"), (11, 0, "r-cpu", "頁內位移（12 bits）")]
EXAMPLES = [
    (0xC0001000, "② 的別名"),
    (0xD0000000, "④ 需求分頁"),
    (0x000B8000, "VGA 文字畫面"),
]


def split():
    W, GAP, X0 = 23, 14, 110
    out = ['<svg viewBox="0 0 900 330" role="img" aria-label="三個虛擬位址拆成三段：'
           '0xC0001000 是目錄索引 768、表索引 1、位移 0；0xD0000000 是目錄索引 832、表索引 0、位移 0；'
           '0x000B8000 是目錄索引 0、表索引 184、位移 0。最高 10 bits 選 page directory 的第幾項，'
           '中間 10 bits 選 page table 的第幾項，最低 12 bits 是頁裡的第幾個 byte">']

    def xbit(b):                      # bit b 的格子左緣
        i = 31 - b
        g = 0 if b >= 22 else (1 if b >= 12 else 2)
        return X0 + i * W + g * GAP
    # 欄位標頭
    for hi, lo, cls, name in GROUPS:
        x1, x2 = xbit(hi), xbit(lo) + W
        out.append(f'<rect class="s-box {cls}" x="{x1}" y="12" width="{x2 - x1 - 2}" height="22" rx="3"/>')
        out.append(f'<text class="s-lbl" x="{(x1 + x2) / 2:.0f}" y="28" text-anchor="middle">{esc(name)}</text>')
        out.append(f'<text class="s-mono" x="{x1 + 2}" y="50">{hi}</text>')
        out.append(f'<text class="s-mono" x="{x2 - 4}" y="50" text-anchor="end">{lo}</text>')
    for r, (va, note) in enumerate(EXAMPLES):
        y = 64 + r * 88
        out.append(f'<text class="s-key" x="20" y="{y + 20}">0x{va:08X}</text>')
        out.append(f'<text class="s-sm" x="20" y="{y + 40}">{esc(note)}</text>')
        for b in range(31, -1, -1):
            bit = (va >> b) & 1
            x = xbit(b)
            cls = "s-box r-asm" if b >= 22 else ("s-box r-c" if b >= 12 else "s-box r-cpu")
            op = '' if bit else ' fill-opacity="0.3"'
            out.append(f'<rect class="{cls}" x="{x}" y="{y}" width="{W - 3}" height="30"{op}/>')
            hl = ' hl' if bit else ''
            out.append(f'<text class="s-hex{hl}" x="{x + (W - 3) / 2:.1f}" y="{y + 21}" text-anchor="middle">{bit}</text>')
        d, t, o = va >> 22, (va >> 12) & 0x3FF, va & 0xFFF
        for (hi, lo, _, _), txt in zip(GROUPS, (f"= 0x{d:03X} = {d}", f"= 0x{t:03X} = {t}", f"= 0x{o:03X}")):
            x1, x2 = xbit(hi), xbit(lo) + W
            out.append(f'<text class="s-mono" x="{(x1 + x2) / 2:.0f}" y="{y + 50}" text-anchor="middle">{txt}</text>')
    out.append('<text class="s-sm" x="450" y="322" text-anchor="middle">'
               '每一段都是「第幾個」：目錄 1024 項 × 表 1024 項 × 頁 4096 bytes = 4 GB</text>')
    out.append("</svg>")
    return "\n".join(out)


# ---------------------------------------------------------------- PDE / PTE 的 32 bits
FIELDS = [  # (hi, lo, 名稱, 說明, 我們有用嗎)
    (31, 12, "實體位址的高 20 bits", "PDE：page table；PTE：頁框", True),
    (11, 9, "AVL", "給 OS 自己用", False),
    (8, 8, "G", "", False),
    (7, 7, "PS", "", False),
    (6, 6, "D", "", False),
    (5, 5, "A", "", "cpu"),
    (4, 4, "PCD", "", False),
    (3, 3, "PWT", "", False),
    (2, 2, "U/S", "", True),
    (1, 1, "R/W", "", True),
    (0, 0, "P", "", True),
]


def entry():
    X0, X1 = 40, 860
    # 高 20 bits 一格寬、低 12 bits 每個 bit 一格
    big = 300
    small = (X1 - X0 - big) / 12
    out = ['<svg viewBox="0 0 900 315" role="img" aria-label="一個 32-bit 的 PDE 或 PTE：bits 31 到 12 是 4 KB 對齊的實體位址'
           '（PDE 指向 page table，PTE 指向頁框），低 12 bits 是旗標：bit 0 P 存在、bit 1 R/W 可寫、bit 2 U/S 使用者可用、'
           'bit 3 PWT 與 bit 4 PCD 管快取、bit 5 A 被讀過、bit 6 D 被寫過、bit 7 PS 大頁、bit 8 G 全域、bits 9 到 11 給 OS 用。'
           '這一章只設 P、R/W，U/S 定義了但沒開；A 是 CPU 查表時自己設的。下面兩個從 QEMU 讀出來的例子：'
           'PDE 0x00103023 指向 0x00103000 的 page table，PTE 0x00102023 指向 0x00102000 的頁框，都是存在、可寫、被存取過">']

    def span(hi, lo):
        if lo >= 12:
            return X0, X0 + big
        x2 = X0 + big + (11 - lo + 1) * small
        x1 = X0 + big + (11 - hi) * small
        return x1, x2
    for hi, lo, name, _, used in FIELDS:
        x1, x2 = span(hi, lo)
        cls = "s-box r-cpu" if used == "cpu" else ("s-box r-c" if used else "s-box")
        op = '' if used else ' fill-opacity="0.5"'
        out.append(f'<rect class="{cls}" x="{x1:.1f}" y="30" width="{x2 - x1 - 2:.1f}" height="40" rx="3"{op}/>')
        tcls = "s-lbl" if used else "s-sm"
        out.append(f'<text class="{tcls}" x="{(x1 + x2) / 2:.1f}" y="55" text-anchor="middle">{esc(name)}</text>')
        lab = f"{hi}–{lo}" if hi != lo else f"{hi}"
        out.append(f'<text class="s-mono" x="{(x1 + x2) / 2:.1f}" y="22" text-anchor="middle">{lab}</text>')
    out.append('<text class="s-sm" x="190" y="90" text-anchor="middle">PDE：page table 的位址　PTE：頁框的位址</text>')
    # 三個有用的旗標的說明
    # 越右邊的 bit 說明放越下面，引線才不會穿過別的說明
    notes = [(5, "A：CPU 查表時自己設成 1"), (2, "U/S：1 = ring 3 也能用（這一章沒開）"),
             (1, "R/W：1 = 可寫（CR0.WP=0 時 ring 0 不看它）"), (0, "P：1 = 這一項有效；0 = 一碰就 #PF")]
    for i, (b, txt) in enumerate(notes):
        x1, x2 = span(b, b)
        cx = (x1 + x2) / 2
        y = 108 + i * 22
        out.append(f'<path d="M{cx:.1f},72 V{y - 4}" fill="none" stroke="var(--amber)" stroke-width="1"/>')
        out.append(f'<text class="s-sm" x="{cx - 6:.1f}" y="{y}" text-anchor="end">{esc(txt)}</text>')
    # 兩個實例
    ex = [("PDE[768]", 0x00103023, "→ page table 在 0x00103000"), ("PTE[1]", 0x00102023, "→ 頁框在 0x00102000")]
    for i, (name, v, note) in enumerate(ex):
        y = 190 + i * 46
        out.append(f'<text class="s-lbl" x="40" y="{y + 20}">{name}</text>')
        out.append(f'<rect class="s-box r-c" x="130" y="{y}" width="150" height="30" rx="3"/>')
        out.append(f'<text class="s-hex" x="205" y="{y + 21}" text-anchor="middle">0x{v >> 12:05X}</text>')
        out.append(f'<rect class="s-box r-cpu" x="284" y="{y}" width="90" height="30" rx="3"/>')
        out.append(f'<text class="s-hex hl" x="329" y="{y + 21}" text-anchor="middle">0x{v & 0xFFF:03X}</text>')
        out.append(f'<text class="s-sm" x="390" y="{y + 13}">= 0x{v:08X} {esc(note)}</text>')
        out.append(f'<text class="s-sm" x="390" y="{y + 28}">低 12 bits 0x023 = P（1）+ R/W（2）+ A（0x20）</text>')
    out.append('<text class="s-sm" x="40" y="302">位址只存高 20 bits，所以 page table 與頁框都要 4 KB 對齊；'
               '沒對齊的話，真正位址的低 12 bits 會被當成旗標</text>')
    out.append("</svg>")
    return "\n".join(out)


# ---------------------------------------------------------------- 虛擬位址空間 → 實體位址（不照比例）
VIRT = [  # (由上而下, 標籤, 位址, 高, 種類)
    ("0xE0000000 以上：沒有映射", "0xe0000000", 34, "g"),
    ("需求分頁區（其他頁還沒映射）", "0xd0001000", 46, "g2"),
    ("0xD0000000：④ 第一次寫時才配", "0xd0000000", 26, "m"),
    ("0xD0000000 以下沒有映射", "0xc0002000", 40, "g"),
    ("0xC0001000：② 別名", "0xc0001000", 26, "m"),
    ("0xC0000000：③ 已解除", "0xc0000000", 26, "x"),
    ("0x400000 到 0xBFFFFFFF：沒有映射", "0x00400000", 56, "g"),
    ("0 – 4 MB：一對一映射", "0x00000000", 108, "id"),
]
PHYS = [  # 放大的 0 ~ 4 MB（由上而下）
    ("0x105000", "page table（給 0xD0000000）", "c"),
    ("0x104000", "④ 需求分頁配到的頁", "d"),
    ("0x103000", "page table（給 0xC0000000）", "c"),
    ("0x102000", "①② 的資料頁：0xcafebabe", "d"),
    ("0x101000", "page table（給 0 – 4 MB）", "c"),
    ("0x100000", "page directory（CR3 指這裡）", "c"),
    ("0x0B8000", "VGA 文字畫面", "r"),
    ("0x090000", "堆疊頂（往下長）", "a"),
    ("0x00C000", "PMM 的 bitmap", "a"),
    ("0x007E00", "kernel（程式碼與資料）", "a"),
    ("0x000500", "E820 地圖", "a"),
]


def space():
    out = ['<svg viewBox="0 0 900 445" role="img" aria-label="自我測試做完時的映射（不照比例）。左邊是 4 GB 的虛擬位址空間，'
           '右邊是實體記憶體的前 4 MB 放大。虛擬 0 到 4 MB 一對一映射到實體 0 到 4 MB，裡面有 E820 地圖、kernel、bitmap、堆疊、VGA，'
           '以及 PMM 配出的 page directory 0x100000、三張 page table 0x101000、0x103000、0x105000 和兩個資料頁。'
           '虛擬 0xC0001000 指向 0x102000；0xC0000000 原本也指向 0x102000，已解除；0xD0000000 指向 0x104000。其他虛擬位址都沒有映射">']
    defs = ('<defs><marker id="s10-ar-space" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" '
            'orient="auto"><path d="M0,0 L10,5 L0,10 z" fill="var(--amber)"/></marker></defs>')
    out.append(defs)
    out.append('<text class="s-head" x="120" y="20">虛擬位址（4 GB，不照比例）</text>')
    out.append('<text class="s-head" x="560" y="20">實體位址：前 4 MB 放大</text>')
    cls = {"g": "s-box", "g2": "s-box r-c", "m": "s-box r-c", "x": "s-box r-bios", "id": "s-box r-asm"}
    y = 30
    rows = {}
    out.append('<text class="s-mono" x="112" y="40" text-anchor="end">0xffffffff</text>')
    for label, addr, h, kind in VIRT:
        dash = ' stroke-dasharray="4 3"' if kind in ("g", "g2", "x") else ""
        op = ' fill-opacity="0.4"' if kind in ("g", "g2") else ""
        out.append(f'<rect class="{cls[kind]}" x="120" y="{y}" width="290" height="{h}"{dash}{op}/>')
        tc = "s-sm" if kind in ("g", "g2", "x") else "s-lbl"
        out.append(f'<text class="{tc}" x="265" y="{y + h / 2 + 4:.0f}" text-anchor="middle">{esc(label)}</text>')
        out.append(f'<text class="s-mono" x="112" y="{y + h - 3}" text-anchor="end">{addr}</text>')
        rows[addr] = (y, h)
        y += h
    vbot = y
    # 右邊
    pc = {"c": "s-box r-c", "d": "s-box r-cpu", "r": "s-box r-bios", "a": "s-box r-asm"}
    ry, rh = 30, 30
    prow = {}
    gap_h = 30
    out.append(f'<rect class="s-box" x="640" y="{ry}" width="240" height="{gap_h - 4}" fill-opacity="0.4" stroke-dasharray="4 3"/>')
    out.append(f'<text class="s-mono" x="648" y="{ry + 17}">0x3fffff</text>')
    out.append(f'<text class="s-sm" x="790" y="{ry + 17}" text-anchor="middle">還沒配出去的頁框</text>')
    ry += gap_h
    for addr, label, kind in PHYS:
        out.append(f'<rect class="{pc[kind]}" x="640" y="{ry}" width="240" height="{rh - 4}" rx="3"/>')
        out.append(f'<text class="s-mono" x="648" y="{ry + 17}">{addr}</text>')
        out.append(f'<text class="s-sm" x="790" y="{ry + 17}" text-anchor="middle">{esc(label)}</text>')
        prow[addr] = ry
        ry += rh
    pbot = ry - 4
    # 一對一映射：虛擬 0–4MB 對到整個右欄
    iy, ih = rows["0x00000000"]
    out.append(f'<path d="M410,{iy} L636,30 L636,{pbot} L410,{iy + ih} z" fill="var(--c-asm)" fill-opacity="0.08" stroke="none"/>')
    out.append(f'<line x1="410" y1="{iy}" x2="636" y2="30" stroke="var(--c-asm)" stroke-dasharray="3 3"/>')
    out.append(f'<line x1="410" y1="{iy + ih}" x2="636" y2="{pbot}" stroke="var(--c-asm)" stroke-dasharray="3 3"/>')
    out.append(f'<text class="s-sm" x="430" y="{iy + ih - 14}">虛擬 = 實體</text>')

    def arrow(vaddr, paddr, dashed=False):
        vy, vh = rows[vaddr]
        py = prow[paddr] + (rh - 4) / 2
        d = ' stroke-dasharray="5 3"' if dashed else ''
        out.append(f'<path d="M410,{vy + vh / 2:.0f} C500,{vy + vh / 2:.0f} 540,{py:.0f} 634,{py:.0f}" fill="none" '
                   f'stroke="var(--amber)" stroke-width="1.6"{d} marker-end="url(#s10-ar-space)"/>')
    arrow("0xd0000000", "0x104000")
    arrow("0xc0001000", "0x102000")
    vy, vh = rows["0xc0000000"]
    out.append(f'<path d="M410,{vy + vh / 2:.0f} H470" fill="none" stroke="var(--bad)" stroke-width="1.6" stroke-dasharray="5 3"/>')
    out.append(f'<text class="s-key" x="476" y="{vy + vh / 2 + 5:.0f}">✕</text>')
    out.append(f'<text class="s-sm" x="20" y="{vbot + 22}">有映射的只有三段（0xC0000000 那一頁已經解除）；碰到其他任何位址都會 #PF。</text>')
    out.append(f'<text class="s-sm" x="20" y="{vbot + 40}">頁表本身也在一對一映射裡，所以 kernel 可以直接用實體位址改它們。</text>')
    out.append("</svg>")
    return "\n".join(out)


# ---------------------------------------------------------------- 一層表 vs 兩層表的大小
def size():
    out = ['<svg viewBox="0 0 900 220" role="img" aria-label="如果只用一層表，4 GB 要 1048576 個項目、每個 4 bytes，'
           '一張表 4 MB，而且整張都要在；兩層表只要 page directory 4 KB 加上真的有用到的 page table，'
           '這一章用到三張，總共 16 KB">']
    out.append('<text class="s-head" x="20" y="24">要描述 4 GB 的虛擬位址空間，表要多大？</text>')
    # 一層：4 MB = 1024 個 4KB 小格，畫成一條長條（比例）
    scale = 840 / 4096  # 每 KB 幾 px
    out.append('<text class="s-lbl" x="20" y="58">一層表：2²⁰ 項 × 4 bytes = 4 MB，整張都要在</text>')
    out.append(f'<rect class="s-box r-bios" x="20" y="68" width="{4096 * scale:.0f}" height="28" rx="3"/>')
    out.append('<text class="s-sm" x="440" y="87" text-anchor="middle">4096 KB（每一個行程一份）</text>')
    out.append('<text class="s-lbl" x="20" y="132">兩層表（這一章）：page directory 1 張 + page table 3 張 = 16 KB</text>')
    # 實際比例：16 KB 只有不到 4 px 寬，畫一條細線；旁邊放大
    out.append(f'<rect x="20" y="142" width="{16 * scale:.1f}" height="28" fill="var(--amber)"/>')
    out.append('<text class="s-sm" x="34" y="161">← 實際比例（16 KB）</text>')
    out.append('<text class="s-sm" x="210" y="161">放大來看：</text>')
    x = 280
    for lab in ("PD", "PT 0", "PT 768", "PT 832"):
        out.append(f'<rect class="s-box r-c" x="{x}" y="142" width="66" height="28" rx="3"/>')
        out.append(f'<text class="s-mono" x="{x + 33}" y="161" text-anchor="middle">{lab}</text>')
        x += 70
    out.append(f'<text class="s-sm" x="{x + 8}" y="161">每格 4 KB；其他 1021 個 PDE 是 0，不用表</text>')
    out.append('<text class="s-sm" x="20" y="200">代價：每次查表多讀一次記憶體（目錄 → 表 → 頁）。TLB 把查過的結果記起來，'
               '大部分存取不用真的查。</text>')
    out.append("</svg>")
    return "\n".join(out)


if __name__ == "__main__":
    print({"split": split, "entry": entry, "space": space, "size": size}[sys.argv[1]]())
