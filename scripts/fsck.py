#!/usr/bin/env python3
"""fsck.py — 在主機上檢查 vibeOS 寫過的 FAT12 檔案系統有沒有壞（Step 37）

用法：python3 scripts/fsck.py [映像檔]          預設 build/disk.img；也可以直接給 fs.img

kernel 自己讀得回來不代表沒壞：它讀的是記憶體裡的 FAT，硬碟上那一份可能是舊的。
這裡只看硬碟上的 byte，照 FAT 的規格重新走一遍：
  兩份 FAT 一樣；每個檔案的鏈都在範圍內、走得完，長度和目錄項寫的大小對得上；
  沒有兩個檔案共用 cluster；沒有「FAT 說有人用、但是沒有檔案指到」的 cluster（漏掉的空間）；同一個目錄沒有同名的。
  Step 38 起走完整棵樹：每個子目錄的前兩項是「.」（指到自己）與「..」（指到上一層，根目錄寫 0），大小寫 0。
有任何一項不對就印出來，結束碼 1。
"""
import os
import re
import struct
import sys

SECTOR = 512


def find_fs(img):
    """映像檔裡 FAT 從哪個磁區開始：整顆硬碟就看 layout.h，fs.img 從 0 開始"""
    if len(img) >= SECTOR and img[3:11] == b"VIBEOS  ":
        return 0
    layout = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../kernel/layout.h"), encoding="utf-8").read()
    return 1 + int(re.search(r"#define KERNEL_SECTORS\s+(\d+)", layout).group(1))


def check(img):
    """回傳（問題的清單, 檔案數, 空的 cluster 數）"""
    bad = []
    fs = img[find_fs(img) * SECTOR:]
    if fs[510:512] != b"\x55\xaa":
        return ["boot sector 的結尾不是 55 aa"], 0, 0
    bps, spc, reserved, nfats, root_entries, total = struct.unpack("<HBHBHH", fs[11:21])
    fatsz = struct.unpack("<H", fs[22:24])[0]
    root = reserved + nfats * fatsz
    data = root + (root_entries * 32 + SECTOR - 1) // SECTOR
    nclusters = (total - data) // spc
    fats = [fs[(reserved + i * fatsz) * SECTOR:(reserved + (i + 1) * fatsz) * SECTOR] for i in range(nfats)]
    for i in range(1, nfats):
        if fats[i] != fats[0]:
            where = next(k for k in range(len(fats[0])) if fats[i][k] != fats[0][k])
            bad.append(f"第 {i + 1} 份 FAT 和第 1 份不一樣（從 byte {where} 起）")

    def entry(n):
        w = fats[0][n * 3 // 2] | fats[0][n * 3 // 2 + 1] << 8
        return w >> 4 if n & 1 else w & 0xFFF

    owner = {}

    def chain(first, who):
        """走一條鏈，回傳它的 cluster；有問題就記下來"""
        got, c = [], first
        while c < 0xFF8:
            if not 2 <= c < nclusters + 2:
                bad.append(f"{who}：鏈走到 {c}，不是資料區的 cluster")
                break
            if c in owner:
                bad.append(f"{who}：cluster {c} 已經是 {owner[c]} 的" + ("（繞成一圈）" if owner[c] == who else ""))
                break
            owner[c] = who
            got.append(c)
            c = entry(c)
        return got

    files = 0

    def directory(area, path, me, parent):
        """走一個目錄。me、parent 是自己與上一層的第一個 cluster（根目錄 0）"""
        nonlocal files
        names, dots = set(), {}
        for i in range(0, len(area), 32):
            e = area[i:i + 32]
            if e[0] == 0:
                break
            if e[0] == 0xE5 or e[11] & 0x08:
                continue
            first, size = struct.unpack("<HI", e[26:32])
            if e[0] == 0x2E:                                 # 「.」開頭：. 或 ..
                dots[i // 32] = (e[:11].decode("latin-1").rstrip(), first, size, e[11])
                continue
            name = path + e[:8].decode("latin-1").rstrip() + ("." + e[8:11].decode("latin-1").rstrip()).rstrip(".")
            if name in names:
                bad.append(f"有兩個 {name}")
            names.add(name)
            if e[11] & 0x10:
                got = chain(first, name + "/") if first else []
                if size or not got:
                    bad.append(f"{name}/：目錄的大小要是 0（現在 {size}）、至少要有 1 個 cluster（現在 {len(got)}）")
                directory(b"".join(fs[(data + (c - 2) * spc) * SECTOR:(data + (c - 1) * spc) * SECTOR] for c in got),
                          name + "/", first, me)
                continue
            files += 1
            got = chain(first, name) if first else []
            need = (size + spc * SECTOR - 1) // (spc * SECTOR)
            if len(got) != need:
                bad.append(f"{name}：大小 {size} 要 {need} 個 cluster，鏈上有 {len(got)} 個")
        want = {0: (".", me, 0, 0x10), 1: ("..", parent, 0, 0x10)} if me else {}
        if dots != want:
            bad.append(f"{path}：. 與 .. 應該是 {want}，現在是 {dots}")

    directory(fs[root * SECTOR:data * SECTOR], "", 0, 0)
    lost = [c for c in range(2, nclusters + 2) if entry(c) and c not in owner]
    if lost:
        bad.append(f"{len(lost)} 個 cluster 有人用、但是沒有檔案指到：{lost[:8]}")
    return bad, files, sum(entry(c) == 0 for c in range(2, nclusters + 2))


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "build/disk.img"
    bad, files, free = check(open(path, "rb").read())
    for b in bad:
        print(f"FAIL: {path}: {b}")
    if not bad:
        print(f"PASS: {path} 的檔案系統是好的：{files} 個檔案，{free} 個空的 cluster")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
