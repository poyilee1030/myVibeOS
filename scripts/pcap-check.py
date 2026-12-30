#!/usr/bin/env python3
"""pcap-check.py — 線上真的有這些封包嗎（Step 30）。

QEMU 的 filter-dump 站在網卡外面，把進出的每一個封包存成 pcap。kernel 可以說它送了，這裡看線上有沒有。
只用標準函式庫；pcap 的格式：24 bytes 檔頭，之後每個封包 16 bytes 記錄頭（時間、抓到幾 bytes、原本幾 bytes）+ 內容。

檢查（Step 30）：我們這張網卡（52:54:00:12:34:56）送出去的，都是問 10.0.2.2 的那 42 bytes；
每一個都有 64 bytes 的回覆，順序是一問一答；一共 101 組。

用法：python3 scripts/pcap-check.py build/net.pcap
"""
import struct
import sys

OUR_MAC = bytes.fromhex("525400123456")
ASK = bytes.fromhex("ffffffffffff" "525400123456" "0806"           # 給所有人、我送的、內容是 ARP
                    "0001" "0800" "06" "04" "0001"                 # Ethernet、IPv4、長度 6 與 4、這是問題
                    "525400123456" "0a00020f" "000000000000" "0a000202")
ROUNDS = 101


def packets(path):
    data = open(path, "rb").read()
    if len(data) < 24 or data[:4] not in (b"\xd4\xc3\xb2\xa1", b"\xa1\xb2\xc3\xd4"):
        raise ValueError(f"{path} 不是 pcap 檔")
    end = "<" if data[0] == 0xD4 else ">"
    at, out = 24, []
    while at + 16 <= len(data):
        _, _, n, full = struct.unpack(end + "IIII", data[at:at + 16])
        if n != full or at + 16 + n > len(data):
            raise ValueError(f"第 {len(out) + 1} 個封包不完整")
        out.append(data[at + 16:at + 16 + n])
        at += 16 + n
    return out


def check(pkts):
    """回傳錯誤的清單；空的 = 通過"""
    bad, waiting, rounds = [], False, 0
    for i, p in enumerate(pkts, 1):
        if p[6:12] == OUR_MAC:
            if p != ASK:
                bad.append(f"第 {i} 個：送出去的不是那 42 bytes（{len(p)} bytes：{p[:16].hex(' ')} …）")
            if waiting:
                bad.append(f"第 {i} 個：上一個問題還沒有回覆就又問了")
            waiting = True
        elif p[12:14] == b"\x08\x06" and p[20:22] == b"\x00\x02":
            if not waiting:
                bad.append(f"第 {i} 個：沒有人問就有回覆")
            if len(p) != 64 or p[:6] != OUR_MAC or p[28:32] != bytes([10, 0, 2, 2]):
                bad.append(f"第 {i} 個：回覆不對（{len(p)} bytes：{p[:16].hex(' ')} …）")
            waiting = False
            rounds += 1
    if rounds != ROUNDS:
        bad.append(f"一問一答應該有 {ROUNDS} 組，線上有 {rounds} 組")
    return bad


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "build/net.pcap"
    try:
        pkts = packets(path)
    except (OSError, ValueError) as e:
        print(f"FAIL: {e}")
        return 1
    bad = check(pkts)
    for line in bad[:10]:
        print("FAIL:", line)
    if not bad:
        print(f"PASS: {path} 有 {len(pkts)} 個封包：{ROUNDS} 次 ARP 詢問，每次都有回覆")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
