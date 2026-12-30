#!/usr/bin/env python3
"""test_fsck.py — 把好的映像檔改壞，fsck.py 每一種都要抓得到（Step 37）

用法：python3 scripts/test_fsck.py [build/fs.img]
"""
import struct
import sys

import fsck

GOOD = bytearray(open(sys.argv[1] if len(sys.argv) > 1 else "build/fs.img", "rb").read())
FAT = [1 * 512, 3 * 512]                 # 兩份 FAT 從哪個 byte 起（mkfat.py 的佈局）
ROOT = 5 * 512


def fat_set(img, n, v, copies=(0, 1)):
    for k in copies:
        at = FAT[k] + n * 3 // 2
        w = img[at] | img[at + 1] << 8
        w = (w & 0xF) | v << 4 if n & 1 else (w & 0xF000) | v
        img[at], img[at + 1] = w & 0xFF, w >> 8


def fat_get(img, n):
    w = img[FAT[0] + n * 3 // 2] | img[FAT[0] + n * 3 // 2 + 1] << 8
    return w >> 4 if n & 1 else w & 0xFFF


def entry_of(img, name11):
    return next(i for i in range(ROOT, ROOT + 64 * 32, 32) if img[i:i + 11] == name11)


def case(name, change, want):
    img = bytearray(GOOD)
    change(img)
    bad, _, _ = fsck.check(img)
    ok = any(want in b for b in bad) if want else not bad
    print(("ok   " if ok else "FAIL ") + name + ("" if ok else f"：{bad}"))
    return ok


NOTES = entry_of(GOOD, b"NOTES   TXT")   # 鏈 2 9 16 23，1600 bytes
README = entry_of(GOOD, b"README  TXT")  # 鏈 30


UNUSED = next(c for c in range(2, 505) if fat_get(GOOD, c) == 0)


def size(at, v):
    return lambda img: img.__setitem__(slice(at + 28, at + 32), struct.pack("<I", v))


def twin(img):
    img[README:README + 11] = b"NOTES   TXT"


ok = [
    case("沒改過的是好的", lambda img: None, None),
    case("只有第二份 FAT 改了", lambda img: fat_set(img, 9, 0, copies=(1,)), "不一樣"),
    case("鏈提早結束", lambda img: fat_set(img, 9, 0xFFF), "鏈上有 2 個"),
    case("鏈斷在 0", lambda img: fat_set(img, 9, 0), "不是資料區"),
    case("鏈繞成一圈", lambda img: fat_set(img, 23, 2), "繞成一圈"),
    case("接到別人的檔案", lambda img: fat_set(img, 23, 30), "已經是"),
    case("大小比鏈長", size(NOTES, 3000), "要 6 個"),
    case("大小比鏈短", size(NOTES, 1000), "要 2 個"),
    case("漏掉一個 cluster", lambda img: fat_set(img, UNUSED, 0xFFF), "沒有檔案指到"),
    case("兩個同名的檔案", twin, "有兩個"),
]
sys.exit(0 if all(ok) else 1)
