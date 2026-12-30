#!/usr/bin/env python3
"""mem-check.py — 序列埠紀錄裡第一次與最後一次 mem，用掉的記憶體要一樣多（Step 33）。

不能直接比印出來的數字：kernel heap 會長大、不會縮，長到幾頁要看當時同時有幾個行程，機器快慢不同就不一樣。
所以比兩個不受它影響的：空頁框加 heap 佔的頁（heap 長一頁，空頁框就少一個），和 heap 裡用掉的 bytes。
Step 35 起 shell 自己的 text 也是跑到才讀進來，中間多跑一個指令，空頁框就可能少一個；答應了還沒配的也同時少一頁，
所以空頁框要先扣掉答應了的。
用法：python3 scripts/mem-check.py build/serial-dns.log
"""
import re
import sys

LINE = re.compile(r"^mem: (\d+) free frames .*, (\d+) promised; heap (\d+) pages, \d+ blocks, (\d+) bytes free", re.M)
log = open(sys.argv[1], encoding="utf-8", errors="replace").read()
seen = [(int(f) - int(o) + int(p), int(p) * 4096 - int(b)) for f, o, p, b in LINE.findall(log)]
if len(seen) < 2 or seen[0] != seen[-1]:
    print(f"FAIL: 前後的 mem 不一樣（或沒有打兩次）。（空頁框－答應了的＋heap 頁, heap 用掉的 bytes）：{seen}")
    sys.exit(1)
print(f"PASS: 前後用掉的記憶體一樣：空頁框－答應了的＋heap {seen[0][0]} 頁，heap 用掉 {seen[0][1]} bytes")
