#!/usr/bin/env python3
"""segoff.py：把 real mode 的「段:偏移」換算成實體位址（段 × 16 + 偏移）。"""

PAIRS = [
    (0x0000, 0x7C00),   # boot.S 用的寫法：DS = 0
    (0x07C0, 0x0000),   # 另一種寫法，指到同一個位址
    (0x0700, 0x0C00),
    (0x0000, 0x7E00),   # Stage 2 的載入位址
    (0xB800, 0x0000),   # VGA 文字畫面
    (0xFFFF, 0x0010),   # 剛好跨過 1 MB
    (0xFFFF, 0xFFFF),   # real mode 能寫出的最大位址
]

for seg, off in PAIRS:
    phys = seg * 16 + off
    line = f"{seg:04X}:{off:04X} -> 0x{phys:05X}"
    if phys > 0xFFFFF:
        line += f"  (超過 1 MB；A20 關著時會繞回 0x{phys & 0xFFFFF:05X})"
    print(line)
