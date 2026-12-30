#!/usr/bin/env python3
"""pci-check.py — kernel 掃到的 PCI 裝置，和 QEMU 自己說的一不一樣（Step 29）。

kernel 開機時印出它在匯流排 0 找到的每一個裝置；tests/boot.keys 另外請 QEMU monitor 執行 info pci，
輸出在 build/serial.monitor.log。兩邊都整理成
    （裝置號, 功能號）→（vendor:device, 中斷線）
再比對，少一個、多一個、中斷線不同都算失敗；網卡另外比 BAR0 的起點與結尾。
這樣驗證的不是「kernel 印了我們寫在期望檔裡的字」，而是「kernel 看到的和機器真的有的一樣」。

用法：python3 scripts/pci-check.py [build/serial.log [build/serial.monitor.log]]
"""
import re
import sys

NIC = "8086:100e"


def from_kernel(text):
    devs, bar = {}, None
    for m in re.finditer(r"^  00:([0-9a-f]{2})\.(\d) ([0-9a-f]{4}:[0-9a-f]{4}) class \S+ \w+(?:, IRQ (\d+))?\s*$", text, re.M):
        devs[int(m[1], 16), int(m[2])] = (m[3], int(m[4]) if m[4] else None)
    m = re.search(r"BAR0 = memory 0x([0-9a-f]{8}) - 0x([0-9a-f]{8})", text)
    if m:
        bar = int(m[1], 16), int(m[2], 16)
    return devs, bar


def from_qemu(text):
    devs, bar = {}, None
    blocks = re.split(r"^\s*Bus\s+", text, flags=re.M)[1:]
    for b in blocks:
        head = re.match(r"(\d+), device\s+(\d+), function (\d+):", b)
        ident = re.search(r"PCI device ([0-9a-f]{4}:[0-9a-f]{4})", b)
        if not head or not ident or head[1] != "0":
            continue
        irq = re.search(r"IRQ (\d+), pin", b)
        devs[int(head[2]), int(head[3])] = (ident[1], int(irq[1]) if irq else None)
        if ident[1] == NIC:
            m = re.search(r"BAR0: 32 bit memory at 0x([0-9a-f]+) \[0x([0-9a-f]+)\]", b)
            bar = (int(m[1], 16), int(m[2], 16)) if m else None
    return devs, bar


def main():
    log = sys.argv[1] if len(sys.argv) > 1 else "build/serial.log"
    mon = sys.argv[2] if len(sys.argv) > 2 else re.sub(r"\.log$", ".monitor.log", log)
    ours, our_bar = from_kernel(open(log, encoding="utf-8", errors="replace").read().replace("\r", ""))
    real, real_bar = from_qemu(open(mon, encoding="utf-8", errors="replace").read().replace("\r", ""))
    if not real:
        print(f"FAIL: {mon} 裡沒有 info pci 的輸出")
        return 1
    bad = 0
    for at in sorted(set(ours) | set(real)):
        a, b = ours.get(at), real.get(at)
        if a != b:
            bad = 1
            print(f"FAIL: 00:{at[0]:02x}.{at[1]}：kernel 說 {a}，QEMU 說 {b}")
    if our_bar != real_bar or not real_bar:
        bad = 1
        print(f"FAIL: 網卡的 BAR0：kernel 說 {our_bar}，QEMU 說 {real_bar}")
    if not bad:
        print(f"PASS: {len(real)} 個 PCI 裝置和 QEMU 的 info pci 一致，網卡的 BAR0 在 {real_bar[0]:#x} - {real_bar[1]:#x}")
    return bad


if __name__ == "__main__":
    sys.exit(main())
