#!/usr/bin/env python3
"""test_fsck.py — 把好的映像檔改壞，fsck.py 每一種都要抓得到（Step 37）

用法：python3 scripts/test_fsck.py [build/fs.img]
"""
import struct
import sys

import fsck

GOOD = bytearray(open(sys.argv[1] if len(sys.argv) > 1 else "build/fs.img", "rb").read())
RESERVED, NFATS, _, TOTAL, _, FATSZ = struct.unpack("<HBHHBH", GOOD[14:24])   # BPB：這幾個數字會變（Step 52 從 264 KB 加大到 512 KB）
FAT = [(RESERVED + i * FATSZ) * 512 for i in range(NFATS)]                    # 兩份 FAT 從哪個 byte 起
ROOT = (RESERVED + NFATS * FATSZ) * 512
DATA = ROOT // 512 + 4                                                        # 根目錄 64 項，4 個磁區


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


DOCS = entry_of(GOOD, b"DOCS       ")    # 目錄：一個 cluster，裡面有 . .. PATHS.TXT DEEP


def data_of(at):
    """目錄項 at 指到的 cluster 從哪個 byte 起"""
    return (DATA + struct.unpack("<H", GOOD[at + 26:at + 28])[0] - 2) * 512


DEEP = data_of(DOCS) + 3 * 32
UNUSED = next(c for c in range(2, 2 + TOTAL - DATA) if fat_get(GOOD, c) == 0)


def size(at, v):
    return lambda img: img.__setitem__(slice(at + 28, at + 32), struct.pack("<I", v))


def cluster(at, v):
    return lambda img: img.__setitem__(slice(at + 26, at + 28), struct.pack("<H", v))


def garbage(img):
    at = data_of(DEEP) + 3 * 32
    img[at:at + 32] = b"A" * 32


def log(img, wrong):
    """日誌裡放一批：把磁區 30 寫成它現在的樣子"""
    body = bytes(img[30 * 512:31 * 512])
    rest = struct.pack("<16I", 1, 30, *[0] * 14).ljust(504, b"\0")
    img[512:1024] = struct.pack("<2I", fsck.MAGIC, fsck.fnv(rest + body) + wrong) + rest
    img[1024:1536] = body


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
    case("第二層的 .. 指錯", cluster(data_of(DEEP) + 32, 0), "應該是"),
    case("第一層的 .. 沒寫 0", cluster(data_of(DOCS) + 32, 1), "應該是"),
    case(". 不是指到自己", cluster(data_of(DOCS), 2), "應該是"),
    case("目錄的大小不是 0", size(DOCS, 512), "目錄的大小"),
    case("子目錄的鏈接到別人的檔案", cluster(DEEP, 30), "已經是"),
    case("子目錄裡有垃圾", garbage, "要"),
    case("日誌裡有一批沒做完", lambda img: log(img, 0), "日誌裡還有一批"),
    case("日誌的檢查和不對：不算數", lambda img: log(img, 1), None),
]
sys.exit(0 if all(ok) else 1)
