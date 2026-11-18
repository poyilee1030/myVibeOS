#!/usr/bin/env python3
"""寫作用：把一頁截成整頁圖，再切成幾張方便看的小圖（不出現在章裡）。

用法：python3 docs/_build/tools/shot.py docs/pa.html <輸出目錄> [高度]
      python3 docs/_build/tools/shot.py --figs docs/pa.html <輸出目錄>   # 只截頁面裡的 SVG 圖
需要 google-chrome 與 Pillow。
"""
import subprocess
import sys
from pathlib import Path

from PIL import Image

import re

figs_only = sys.argv[1] == "--figs"
if figs_only:
    sys.argv.pop(1)
page, out = Path(sys.argv[1]).resolve(), Path(sys.argv[2])
if figs_only:
    text = page.read_text(encoding="utf-8")
    head = text.split("<body>")[0]
    figs = re.findall(r'<figure class="fig".*?</figure>', text, re.S)
    tmp = page.with_name(f".{page.stem}-figs.html")
    tmp.write_text(head + '<body><div class="page">' + "\n".join(figs) + "</div></body></html>", encoding="utf-8")
    page = tmp
height = int(sys.argv[3]) if len(sys.argv) > 3 else 20000
out.mkdir(parents=True, exist_ok=True)
full = out / f"{page.stem}-full.png"
subprocess.run(["google-chrome", "--headless=new", "--disable-gpu", "--no-sandbox", "--hide-scrollbars",
                f"--user-data-dir={out / 'chrome-prof'}", f"--window-size=1280,{height}",
                f"--screenshot={full}", page.as_uri()], check=True, capture_output=True, timeout=120)
im = Image.open(full).convert("RGB")
bg = im.getpixel((5, im.height - 5))
bottom = im.height
while bottom > 0 and all(im.getpixel((x, bottom - 1)) == bg for x in range(0, 1280, 16)):
    bottom -= 1
print(f"內容高度 {bottom}px（截圖高度 {im.height}）")
if bottom >= im.height - 2:
    print("⚠ 內容可能超過截圖高度，加大高度再截")
tile = 1500
for i, y in enumerate(range(0, bottom, tile)):
    part = im.crop((0, y, 1280, min(y + tile, bottom)))
    part = part.resize((part.width * 2 // 3, part.height * 2 // 3))
    part.save(out / f"{page.stem}-{i:02d}.png")
print(f"切成 {i + 1} 張：{out}/{page.stem}-NN.png")
if figs_only:
    page.unlink()
