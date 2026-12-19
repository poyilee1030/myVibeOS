#!/usr/bin/env python3
"""寫作用：產生 Step 11 章裡座標多的三張圖，印到 stdout，貼進 docs/_build/src/step11.body.html。
改版面時改這裡重跑，不要手改座標。

用法：python3 docs/_build/tools/svg_step11.py states|header|grow
"""
import math
import sys


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def pw(size):
    """資料區畫多寬：不照比例（16 bytes 和 4080 bytes 差 255 倍），用平方根壓縮"""
    return 30 + 4 * math.sqrt(size)


HW = 22  # 標頭畫多寬

# ---------------------------------------------------------------- 自我測試中 heap 的六個狀態
# (標題, [(用掉?, 大小, 名字, 標頭位址的低位)])
STATES = [
    ("heap_init", [(False, 4080, "", "000")]),
    ("① kmalloc 10、100、32", [(True, 16, "a", "000"), (True, 112, "b", "020"), (True, 32, "c", "0a0"),
                              (False, 3872, "", "0d0")]),
    ("② kfree(b)", [(True, 16, "a", "000"), (False, 112, "", "020"), (True, 32, "c", "0a0"), (False, 3872, "", "0d0")]),
    ("② kmalloc(50)：切開", [(True, 16, "a", "000"), (True, 64, "d", "020"), (False, 32, "", "070"),
                           (True, 32, "c", "0a0"), (False, 3872, "", "0d0")]),
    ("③ kfree(a)、kfree(c)", [(False, 16, "", "000"), (True, 64, "d", "020"), (False, 3968, "", "070")]),
    ("③ kfree(d)：前後合併", [(False, 4080, "", "000")]),
]


def states():
    out = ['<svg viewBox="0 0 900 410" role="img" aria-label="自我測試中 heap 第一頁的六個狀態（寬度不照比例）。'
           '一開始是一個 4080 bytes 的空塊；kmalloc 10、100、32 之後是 a 16、b 112、c 32 三個用掉的區塊加上 3872 的空塊；'
           'kfree(b) 之後 b 變空；kmalloc(50) 拿 b 的位置，切成 64 的 d 和 32 的空塊；kfree(a)、kfree(c) 之後，'
           'c 和後面的 3872、前面的 32 合併成 3968；kfree(d) 之後 d 和前後的空塊合併，回到一個 4080 的空塊">']
    out.append('<text class="s-head" x="20" y="22">heap 第一頁（0xE0000000 起），每一塊 = 標頭 16 bytes + 資料區</text>')
    for r, (title, blocks) in enumerate(STATES):
        y = 44 + r * 58
        out.append(f'<text class="s-lbl" x="20" y="{y + 22}">{esc(title)}</text>')
        x = 220.0
        for used, size, name, addr in blocks:
            out.append(f'<rect class="s-box r-bios" x="{x:.1f}" y="{y}" width="{HW - 2}" height="32" rx="2"/>')
            out.append(f'<text class="s-mono" x="{x + 1:.1f}" y="{y + 46}">{addr}</text>')
            x += HW
            w = pw(size)
            cls = "s-box r-c" if used else "s-box"
            op = '' if used else ' fill-opacity="0.35" stroke-dasharray="4 3"'
            out.append(f'<rect class="{cls}" x="{x:.1f}" y="{y}" width="{w - 3:.1f}" height="32" rx="2"{op}/>')
            label = f"{name} {size}" if name else f"空 {size}"
            tcls = "s-lbl" if used else "s-sm"
            out.append(f'<text class="{tcls}" x="{x + (w - 3) / 2:.1f}" y="{y + 21}" text-anchor="middle">{esc(label)}</text>')
            x += w
    # 圖例
    y = 400
    out.append(f'<rect class="s-box r-bios" x="220" y="{y - 11}" width="12" height="12"/>')
    out.append(f'<text class="s-sm" x="238" y="{y}">標頭（16 bytes）</text>')
    out.append(f'<rect class="s-box r-c" x="360" y="{y - 11}" width="12" height="12"/>')
    out.append(f'<text class="s-sm" x="378" y="{y}">用掉的資料區</text>')
    out.append(f'<rect class="s-box" x="480" y="{y - 11}" width="12" height="12" fill-opacity="0.35" stroke-dasharray="4 3"/>')
    out.append(f'<text class="s-sm" x="498" y="{y}">空塊</text>')
    out.append(f'<text class="s-sm" x="560" y="{y}">標頭下的數字是位址的低 12 bits；寬度不照比例</text>')
    out.append("</svg>")
    return "\n".join(out)


# ---------------------------------------------------------------- 一個標頭的 16 bytes
FIELDS = [
    ("magic", "0xf2eeb10c", "HEAP_FREE（用掉是 0xa110ca7e）"),
    ("size", "0x00002ff0", "資料區 12272 bytes"),
    ("prev", "0x00000000", "前一塊：第一塊沒有"),
    ("requested", "0x00000000", "空塊：0"),
]


def header():
    out = ['<svg viewBox="0 0 900 250" role="img" aria-label="一個區塊標頭的 16 bytes，以自我測試做完時 0xE0000000 的那一塊為例：'
           'offset 0 是 magic 0xf2eeb10c，表示空塊；offset 4 是 size 0x2ff0，也就是 12272；offset 8 是 prev，第一塊是 0；'
           'offset 12 是 requested，空塊是 0。資料區從 offset 16 開始，kmalloc 回傳的就是這個位址；'
           '下一塊的標頭在 0xE0000000 + 16 + 12272 = 0xE0003000，也就是 heap 的結尾">']
    out.append('<text class="s-head" x="20" y="22">struct block（16 bytes）：QEMU 的 x /4xw 0xe0000000 讀到的值</text>')
    x0, w = 40, 170
    for i, (name, val, note) in enumerate(FIELDS):
        x = x0 + i * w
        out.append(f'<text class="s-mono" x="{x + 4}" y="50">+{i * 4}</text>')
        out.append(f'<rect class="s-box r-bios" x="{x}" y="56" width="{w - 4}" height="56" rx="3"/>')
        out.append(f'<text class="s-lbl" x="{x + (w - 4) / 2}" y="78" text-anchor="middle">{name}</text>')
        out.append(f'<text class="s-hex" x="{x + (w - 4) / 2}" y="102" text-anchor="middle">{val}</text>')
        out.append(f'<text class="s-sm" x="{x + (w - 4) / 2}" y="132" text-anchor="middle">{esc(note)}</text>')
    x = x0 + 4 * w
    out.append(f'<text class="s-mono" x="{x + 4}" y="50">+16</text>')
    out.append(f'<rect class="s-box r-c" x="{x}" y="56" width="140" height="56" rx="3" fill-opacity="0.35" stroke-dasharray="4 3"/>')
    out.append(f'<text class="s-lbl" x="{x + 70}" y="78" text-anchor="middle">資料區</text>')
    out.append(f'<text class="s-sm" x="{x + 70}" y="100" text-anchor="middle">kmalloc 回傳這裡</text>')
    out.append('<text class="s-sm" x="40" y="172">下一塊不用存：位址 + 16 + size = 0xE0000000 + 16 + 12272 = 0xE0003000，剛好是 heap 的結尾。</text>')
    out.append('<text class="s-sm" x="40" y="194">往前要靠 prev：kfree 要和前一塊合併時，沒有它就得從頭走一遍。</text>')
    out.append('<text class="s-sm" x="40" y="216">magic 有兩個值，一個欄位同時說「這是標頭」與「空著沒」；不是這兩個值，就是標頭被蓋掉了。</text>')
    out.append('<text class="s-sm" x="40" y="238">16 bytes 剛好讓資料區對齊 16；requested 只是為了看「要了多少、給了多少」。</text>')
    out.append("</svg>")
    return "\n".join(out)


# ---------------------------------------------------------------- heap 長大：虛擬連續、實體不連續
def grow():
    out = ['<svg viewBox="0 0 900 330" role="img" aria-label="kmalloc(10000) 讓 heap 長到三頁。最上面是區塊：'
           '第一塊的標頭在 0xE0000000、10000 bytes 的資料區橫跨三頁，0xE0002720 起是剩下 2256 bytes 的空塊。'
           '中間是虛擬位址：0xE0000000 起連續三頁。下面是實體頁框：第一頁在 0x106000，'
           '0x107000 是 heap 那一區的 page table，第二、三頁在 0x108000 與 0x109000。'
           '虛擬上連續，實體上不連續，中間夾著一張 page table">']
    out.append('<defs><marker id="s11-ar-grow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" '
               'orient="auto"><path d="M0,0 L10,5 L0,10 z" fill="var(--amber)"/></marker></defs>')
    X0, PW = 60, 260

    def bx(off):
        return X0 + off / 4096 * PW
    # 區塊：標頭 0..16，資料 16..10016，空塊標頭 10016..10032，資料到 12288
    out.append('<text class="s-head" x="20" y="20">區塊：kmalloc(10000) 之後</text>')
    y = 30
    out.append(f'<rect class="s-box r-bios" x="{bx(0):.1f}" y="{y}" width="10" height="32" rx="2"/>')
    out.append(f'<rect class="s-box r-c" x="{bx(16) + 2:.1f}" y="{y}" width="{bx(10016) - bx(16) - 4:.1f}" height="32" rx="2"/>')
    out.append(f'<text class="s-lbl" x="{(bx(16) + bx(10016)) / 2:.0f}" y="{y + 21}" text-anchor="middle">big：資料區 10000 bytes，跨三頁</text>')
    out.append(f'<rect class="s-box r-bios" x="{bx(10016):.1f}" y="{y}" width="10" height="32" rx="2"/>')
    out.append(f'<rect class="s-box" x="{bx(10032) + 2:.1f}" y="{y}" width="{bx(12288) - bx(10032) - 4:.1f}" height="32" rx="2" '
               f'fill-opacity="0.35" stroke-dasharray="4 3"/>')
    out.append(f'<text class="s-sm" x="{(bx(10032) + bx(12288)) / 2:.0f}" y="{y + 21}" text-anchor="middle">空 2256</text>')
    out.append(f'<text class="s-mono" x="{bx(10016):.0f}" y="{y + 44}" text-anchor="middle">0xe0002720</text>')
    out.append('<text class="s-head" x="20" y="98">虛擬：0xE0000000 起連續 3 頁（heap 只用這邊的位址）</text>')
    for i in range(3):
        x = X0 + i * PW
        out.append(f'<rect class="s-box r-asm" x="{x}" y="108" width="{PW - 4}" height="30" rx="3"/>')
        out.append(f'<text class="s-mono" x="{x + (PW - 4) / 2}" y="128" text-anchor="middle">0x{0xE0000000 + i * 0x1000:08x}</text>')
    phys = [(0x106000, "heap 第 1 頁", "r-asm"), (0x107000, "heap 那一區的 page table", "r-c"),
            (0x108000, "heap 第 2 頁", "r-asm"), (0x109000, "heap 第 3 頁", "r-asm")]
    PX, PPW = 60, 195
    pos = {}
    for i, (addr, label, cls) in enumerate(phys):
        x = PX + i * PPW
        out.append(f'<rect class="s-box {cls}" x="{x}" y="206" width="{PPW - 6}" height="44" rx="3"/>')
        out.append(f'<text class="s-mono" x="{x + (PPW - 6) / 2}" y="224" text-anchor="middle">0x{addr:08x}</text>')
        out.append(f'<text class="s-sm" x="{x + (PPW - 6) / 2}" y="242" text-anchor="middle">{esc(label)}</text>')
        pos[addr] = x + (PPW - 6) / 2
    for i, addr in enumerate((0x106000, 0x108000, 0x109000)):
        vx = X0 + i * PW + (PW - 4) / 2
        out.append(f'<path d="M{vx:.0f},138 C{vx:.0f},175 {pos[addr]:.0f},165 {pos[addr]:.0f},202" fill="none" '
                   f'stroke="var(--amber)" stroke-width="1.5" marker-end="url(#s11-ar-grow)"/>')
    out.append('<text class="s-head" x="20" y="272">實體：PMM 給什麼就是什麼（info tlb 讀到的）</text>')
    out.append('<text class="s-sm" x="20" y="296">heap 只透過虛擬位址讀寫，所以頁框不必相鄰，也不必在一對一映射的 4 MB 裡；</text>')
    out.append('<text class="s-sm" x="20" y="316">真正要在 4 MB 裡的只有 page table（0x107000），因為 kernel 用實體位址改它（Step 10）。</text>')
    out.append("</svg>")
    return "\n".join(out)


if __name__ == "__main__":
    print({"states": states, "header": header, "grow": grow}[sys.argv[1]]())
