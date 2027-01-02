#!/usr/bin/env python3
"""disk-check.py — QEMU 關掉之後，在主機上讀 os.img，確認 kernel 真的把資料寫進了硬碟（Step 22）。

kernel 的 ata 自我測試把最後一個磁區（LBA = 映像的磁區數 - 1）寫成固定的內容：
開頭是 "vibeOS ATA write test, LBA 5569\\n" 一行，之後第 i 個 byte 是 i & 0xFF。
make 做出來的 os.img 那個磁區全是 0，所以這裡看到內容，就是 kernel 寫的。
檢查通過之後把那個磁區清回 0：同一個映像再開機、再檢查，要 kernel 再寫一次才會通過，
不會被上一次留下的內容騙過。

用法：python3 scripts/disk-check.py build/disk.img（Step 23 起 qemu-check.sh 開的是 os.img 的複本）
"""
import sys

SECTOR = 512


def expected(lba):
    head = f"vibeOS ATA write test, LBA {lba}\n".encode()
    data = bytearray(i & 0xFF for i in range(SECTOR))
    data[:len(head)] = head
    return bytes(data)


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "build/disk.img"
    with open(path, "rb") as f:
        img = f.read()
    if len(img) % SECTOR:
        print(f"FAIL: {path} 不是整數個磁區（{len(img)} bytes）")
        return 1
    lba = len(img) // SECTOR - 1
    got = img[lba * SECTOR:(lba + 1) * SECTOR]
    if got == expected(lba):
        with open(path, "r+b") as f:
            f.seek(lba * SECTOR)
            f.write(bytes(SECTOR))
        print(f"PASS: {path} 的 LBA {lba} 是 kernel 寫的內容：{got.split(b"\n")[0].decode()!r}（已清回 0）")
        return 0
    if got == bytes(SECTOR):
        print(f"FAIL: {path} 的 LBA {lba} 全是 0：kernel 沒有寫進硬碟")
    else:
        print(f"FAIL: {path} 的 LBA {lba} 內容不對：{got[:32]!r}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
