#!/usr/bin/env python3
"""mem-check.py — 序列埠紀錄裡第一次與最後一次 mem 印的數字要一模一樣（Step 33）。

期望檔只能比固定的文字，空頁框的數目會跟著 kernel 的大小變，所以另外比：跑了一堆程式之後，頁框與 heap 一點都沒少。
用法：python3 scripts/mem-check.py build/serial-dns.log
"""
import sys

lines = [x.strip() for x in open(sys.argv[1], encoding="utf-8", errors="replace") if x.startswith("mem: ")]
if len(lines) < 2 or lines[0] != lines[-1]:
    print("FAIL: 前後的 mem 不一樣（或沒有打兩次）：", *lines, sep="\n  ")
    sys.exit(1)
print(f"PASS: 前後的 mem 一樣：{lines[0]}")
