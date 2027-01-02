#!/usr/bin/env python3
"""mkfat.py — 把一個目錄做成 FAT12 磁碟映像（Step 16）

  python3 scripts/mkfat.py fs build/fs.img 1024 [名稱=路徑 ...]

後面的「名稱=路徑」是額外放進根目錄的檔案（Step 17：建置出來的 ELF），排在 fs/ 的東西之後：
fs/ 裡的檔案先配 cluster，所以它們的位置不會因為 ELF 的大小（依工具鏈而不同）而改變。

fs/ 裡的子目錄（Step 38）照樣做進去：每個目錄自己一條 cluster 鏈，開頭兩項是 . 與 ..。
配 cluster 的順序：fs/ 的檔案 → fs/ 的子目錄（與裡面的東西）→ ELF。fs/ 的檔案永遠最先。

只用 Python 標準函式庫。檔名要是 8.3、全部大寫。

佈局（每個磁區 512 bytes，一個 cluster = 1 個磁區）：
  磁區 0        boot sector（BPB：其他部分有多大）
  磁區 1–16     日誌（Step 39）：在 FAT 的「保留區」裡，不認得它的工具會跳過。全 0 = 沒有要重做的
  磁區 17–19    FAT #1
  磁區 20–22    FAT #2（一模一樣的備份）
  磁區 23–26    根目錄：64 個目錄項 × 32 bytes = 2048 bytes
  磁區 27 起    資料區：cluster 2 = 磁區 27，cluster n = 磁區 27 + (n − 2)

為了讓 kernel 的 FAT 驅動「一定要照 FAT 走」，cluster 故意不連續配：
第 k 個配出去的 cluster 是 2 + (7k mod 997)。7 與 997 互質，所以每個 cluster 剛好輪到一次，
相鄰兩個差 7（奇數），FAT12 的奇數項與偶數項都會用到。

根目錄裡另外放兩個「不是檔案」的目錄項，測驅動有沒有跳過：
  一個卷標（屬性 0x08）、一個已刪除的檔案（第一個 byte 0xE5）。
"""
import os
import struct
import sys

SECTOR = 512
LOG_SECTORS = 16      # 日誌：標記 1 個、內容最多 15 個（kernel/journal.h 的 JOURNAL_MAX）
RESERVED = 1 + LOG_SECTORS    # boot sector 與日誌（Step 39）
NFATS = 2
FAT_SECTORS = 3       # 997 個 cluster × 1.5 bytes = 1499 bytes；第 341 項剛好跨在兩個磁區上
ROOT_ENTRIES = 64
ROOT_SECTORS = ROOT_ENTRIES * 32 // SECTOR
MEDIA = 0xF8          # 硬碟
EOC = 0xFFF           # 檔案的最後一個 cluster
STRIDE = 7
DATE = ((2026 - 1980) << 9) | (12 << 5) | 20     # 2026-12-20，固定值，映像才會每次都一樣

ATTR_ARCHIVE = 0x20
ATTR_VOLUME = 0x08
ATTR_DIR = 0x10


def name83(fname):
    base, _, ext = fname.partition(".")
    if not (1 <= len(base) <= 8 and len(ext) <= 3) or fname != fname.upper():
        sys.exit(f"mkfat: {fname!r} is not an upper-case 8.3 name")
    return base.ljust(8).encode("ascii") + ext.ljust(3).encode("ascii")


def dirent(name11, attr, cluster, size):
    # 名稱 11、屬性、保留 10（NT 旗標、建立時間…都填 0）、時間、日期、第一個 cluster、大小
    return struct.pack("<11sB10xHHHI", name11, attr, 0, DATE, cluster, size)


def main():
    if len(sys.argv) < 4:
        sys.exit("usage: mkfat.py <dir> <out.img> <total sectors> [NAME=path ...]")
    src, out, total = sys.argv[1], sys.argv[2], int(sys.argv[3])
    data_start = RESERVED + NFATS * FAT_SECTORS + ROOT_SECTORS
    nclusters = total - data_start
    if not (STRIDE < nclusters < 4085) or nclusters % STRIDE == 0:
        sys.exit(f"mkfat: {nclusters} data clusters does not fit this layout")
    if (nclusters + 1) * 3 // 2 + 2 > FAT_SECTORS * SECTOR:     # 最後一項要讀 2 bytes
        sys.exit("mkfat: too many clusters for the FAT")

    img = bytearray(total * SECTOR)
    fat = [0] * (nclusters + 2)
    fat[0] = 0xF00 | MEDIA
    fat[1] = 0xFFF

    entries = [dirent(b"VIBEOS     ", ATTR_VOLUME, 0, 0),
               b"\xe5" + dirent(b"OLDFILE TXT", ATTR_ARCHIVE, 0, 0)[1:]]
    used = 0

    def alloc(nbytes):
        """配一條放得下 nbytes 的鏈"""
        nonlocal used
        n = (nbytes + SECTOR - 1) // SECTOR
        if used + n > nclusters:
            sys.exit("mkfat: disk full")
        chain = [2 + (STRIDE * k) % nclusters for k in range(used, used + n)]
        used += n
        for a, b in zip(chain, chain[1:] + [EOC]):
            fat[a] = b
        return chain

    def store(chain, data):
        for i, c in enumerate(chain):
            off = (data_start + c - 2) * SECTOR
            piece = data[i * SECTOR:(i + 1) * SECTOR]
            img[off:off + len(piece)] = piece

    def add_file(entries, fname, path, shown):
        data = open(path, "rb").read()
        chain = alloc(len(data))
        store(chain, data)
        entries.append(dirent(name83(fname), ATTR_ARCHIVE, chain[0] if chain else 0, len(data)))
        print(f"mkfat: {shown:12} {len(data):6} bytes  clusters {' '.join(map(str, chain)) or '-'}")

    def add_tree(entries, path, prefix, parent):
        """path 裡的檔案，再來是子目錄；parent 是這個目錄自己的第一個 cluster（根目錄是 0）"""
        names = [f for f in sorted(os.listdir(path)) if not f.startswith(".")]     # .gitkeep 之類：不放
        for f in names:
            if os.path.isfile(os.path.join(path, f)):
                add_file(entries, f, os.path.join(path, f), prefix + f)
        for f in names:
            sub = os.path.join(path, f)
            if os.path.isdir(sub):
                inside = sum(not g.startswith(".") for g in os.listdir(sub))
                chain = alloc((inside + 2) * 32)               # 目錄自己也要 cluster；先配，裡面的東西才寫得出 ..
                print(f"mkfat: {prefix + f + '/':12}        dir    clusters {' '.join(map(str, chain))}")
                mine = [dirent(b".          ", ATTR_DIR, chain[0], 0), dirent(b"..         ", ATTR_DIR, parent, 0)]
                add_tree(mine, sub, prefix + f + "/", chain[0])
                store(chain, b"".join(mine))
                entries.append(dirent(name83(f), ATTR_DIR, chain[0], 0))      # 大小寫 0：目錄規定這樣

    add_tree(entries, src, "", 0)
    for extra in sys.argv[4:]:
        name, _, path = extra.partition("=")
        add_file(entries, name, path, name)
    if len(entries) > ROOT_ENTRIES:
        sys.exit("mkfat: too many files")

    # boot sector：跳躍指令、OEM 名稱、BPB、延伸 BPB、結尾簽名
    bpb = struct.pack("<3s8sHBHBHHBHHHII", b"\xeb\x3c\x90", b"VIBEOS  ",
                      SECTOR, 1, RESERVED, NFATS, ROOT_ENTRIES, total, MEDIA,
                      FAT_SECTORS, 63, 16, 0, 0)
    ebpb = struct.pack("<BBBI11s8s", 0x80, 0, 0x29, 0x20261220, b"VIBEOS     ", b"FAT12   ")
    img[0:len(bpb)] = bpb
    img[36:36 + len(ebpb)] = ebpb
    img[510:512] = b"\x55\xaa"

    # FAT12：兩個項目擠在 3 bytes。偶數項 = 低 12 位，奇數項 = 高 12 位
    fatbytes = bytearray(FAT_SECTORS * SECTOR)
    for n, v in enumerate(fat):
        off = n * 3 // 2
        word = fatbytes[off] | (fatbytes[off + 1] << 8)
        word = (word & 0xF000) | v if n % 2 == 0 else (word & 0x000F) | (v << 4)
        fatbytes[off], fatbytes[off + 1] = word & 0xFF, word >> 8
    for i in range(NFATS):
        off = (RESERVED + i * FAT_SECTORS) * SECTOR
        img[off:off + len(fatbytes)] = fatbytes

    root = (RESERVED + NFATS * FAT_SECTORS) * SECTOR
    for i, e in enumerate(entries):
        img[root + i * 32:root + i * 32 + 32] = e

    with open(out, "wb") as f:
        f.write(img)
    print(f"mkfat: {out}: {total} sectors, {nclusters} clusters, data from sector {data_start}")


if __name__ == "__main__":
    main()
