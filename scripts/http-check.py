#!/usr/bin/env python3
"""http-check.py — tests/get.keys 抓下來存進硬碟的檔案，和網站上的原檔一個 byte 一個 byte 比（Step 47）。

用法：python3 scripts/http-check.py build/disk.img        網站的檔案在 build/www（scripts/http-stub.py 做的）
"""
import sys
from importlib import import_module
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
files = import_module("fsck").tree(bytearray(Path(sys.argv[1]).read_bytes()))
bad = 0
for ours, theirs in (("N.TXT", "notes.txt"), ("M.TXT", "mss")):
    want = (Path("build/www") / theirs).read_bytes()
    if files.get(ours) != want:
        got = files.get(ours)
        print(f"FAIL: {ours} 和網站上的 {theirs} 不一樣：" + ("沒有這個檔案" if got is None else f"{len(got)} bytes，應該 {len(want)}"))
        bad = 1
if not bad:
    print("PASS: 抓下來的檔案和網站上的一樣")
sys.exit(bad)
