#!/usr/bin/env python3
"""pcap-check.py — 線上真的有這些封包嗎（Step 30）。

QEMU 的 filter-dump 站在網卡外面，把進出的每一個封包存成 pcap。kernel 可以說它送了，這裡看線上有沒有。
只用標準函式庫；pcap 的格式：24 bytes 檔頭，之後每個封包 16 bytes 記錄頭（時間、抓到幾 bytes、原本幾 bytes）+ 內容。

檢查：
  Step 30  前 101 組是一問一答：問的都是寫死的那 42 bytes，回覆 64 bytes。
  Step 31  之後 kernel 自己組的 ARP：每個欄位都對；問到了的位址只問過一次；
           沒有人回答的 10.0.2.99 剛好問三次、間隔約一秒；10.0.2.77 問我們，我們回答了。

用法：python3 scripts/pcap-check.py build/net.pcap
"""
import struct
import sys

OUR_MAC, OUR_IP = bytes.fromhex("525400123456"), "10.0.2.15"
EVERYONE = b"\xff" * 6
ASK = bytes.fromhex("ffffffffffff" "525400123456" "0806"           # 給所有人、我送的、內容是 ARP
                    "0001" "0800" "06" "04" "0001"                 # Ethernet、IPv4、長度 6 與 4、這是問題
                    "525400123456" "0a00020f" "000000000000" "0a000202")
ROUNDS = 101


def packets(path):
    """[(時間（秒）, 內容), …]"""
    data = open(path, "rb").read()
    if len(data) < 24 or data[:4] not in (b"\xd4\xc3\xb2\xa1", b"\xa1\xb2\xc3\xd4"):
        raise ValueError(f"{path} 不是 pcap 檔")
    end = "<" if data[0] == 0xD4 else ">"
    at, out = 24, []
    while at + 16 <= len(data):
        sec, usec, n, full = struct.unpack(end + "IIII", data[at:at + 16])
        if n != full or at + 16 + n > len(data):
            raise ValueError(f"第 {len(out) + 1} 個封包不完整")
        out.append((sec + usec / 1e6, data[at + 16:at + 16 + n]))
        at += 16 + n
    return out


def check_rounds(pkts):
    """Step 30：從頭開始的一問一答。回傳（錯誤, 用掉幾個封包）"""
    bad, waiting, rounds = [], False, 0
    for i, (_, p) in enumerate(pkts, 1):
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
            if rounds == ROUNDS:
                return bad, i
    return bad + [f"一問一答應該有 {ROUNDS} 組，線上有 {rounds} 組"], len(pkts)


def ip(b):
    return ".".join(str(x) for x in b)


def check_arp(pkts):
    """Step 31：kernel 自己組的 ARP。回傳（錯誤, 說明）"""
    bad, asks, answers, ours = [], {}, {}, []
    for i, (t, p) in enumerate(pkts, 1):
        if p[12:14] != b"\x08\x06":
            if p[6:12] == OUR_MAC:
                bad.append(f"我們送了一個不是 ARP 的封包（類型 {p[12:14].hex()}）")
            continue
        fixed, op = p[14:20], int.from_bytes(p[20:22], "big")
        smac, sip, tmac, tip = p[22:28], ip(p[28:32]), p[32:38], ip(p[38:42])
        if fixed != bytes.fromhex("000108000604") or op not in (1, 2) or p[6:12] != smac:
            bad.append(f"ARP 第 {i} 個：固定的欄位不對：{p[:42].hex(' ', 2)}")
        elif p[6:12] != OUR_MAC:
            answers[sip] = answers.get(sip, 0) + 1
        elif sip != OUR_IP:
            bad.append(f"ARP 第 {i} 個：我們說自己是 {sip}")
        elif op == 1:
            if p[:6] != EVERYONE or tmac != bytes(6):
                bad.append(f"ARP 第 {i} 個：詢問應該廣播給所有人：{p[:42].hex(' ', 2)}")
            asks.setdefault(tip, []).append(t)
        else:
            if p[:6] != tmac:
                bad.append(f"ARP 第 {i} 個：回答應該只寄給問的人")
            ours.append((tip, tmac.hex(":")))
    for who in ("10.0.2.2", "10.0.2.3"):
        if len(asks.get(who, [])) != 1 or answers.get(who) != 1:
            bad.append(f"{who} 應該問一次、答一次，實際問 {len(asks.get(who, []))} 次、答 {answers.get(who, 0)} 次")
    lost = asks.get("10.0.2.99", [])
    # kernel 用自己的 tick 量過剛好 3 秒；這裡是主機的時鐘，機器忙的時候會差很多，所以放得寬
    gaps = [b - a for a, b in zip(lost, lost[1:])]
    if len(lost) != 3 or not all(0.5 < g < 3 for g in gaps):
        bad.append(f"10.0.2.99 應該每秒問一次、共三次，實際 {len(lost)} 次，間隔 {[round(g, 2) for g in gaps]}")
    if ours != [("10.0.2.77", "02:00:00:00:00:77")]:
        bad.append(f"我們應該只回答過 10.0.2.77，實際 {ours}")
    return bad, "10.0.2.2 與 .3 各問一次，.99 問三次沒有人答，回答了 .77"


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "build/net.pcap"
    try:
        pkts = packets(path)
    except (OSError, ValueError) as e:
        print(f"FAIL: {e}")
        return 1
    bad, used = check_rounds(pkts)
    more, arp = check_arp(pkts[used:])
    bad += more
    for line in bad[:10]:
        print("FAIL:", line)
    if not bad:
        print(f"PASS: {path} 有 {len(pkts)} 個封包：{ROUNDS} 組一問一答；ARP：{arp}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
