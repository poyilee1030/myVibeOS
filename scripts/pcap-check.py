#!/usr/bin/env python3
"""pcap-check.py — 線上真的有這些封包嗎（Step 30）。

QEMU 的 filter-dump 站在網卡外面，把進出的每一個封包存成 pcap。kernel 可以說它送了，這裡看線上有沒有。
只用標準函式庫；pcap 的格式：24 bytes 檔頭，之後每個封包 16 bytes 記錄頭（時間、抓到幾 bytes、原本幾 bytes）+ 內容。

檢查：
  Step 30  前 101 組是一問一答：問的都是寫死的那 42 bytes，回覆 64 bytes。
  Step 31  之後 kernel 自己組的 ARP：每個欄位都對；問到了的位址只問過一次；
           沒有人回答的 10.0.2.99 剛好問三次、間隔約一秒；10.0.2.77 問我們，我們回答了。
  Step 32  每一個 IP 與 ICMP 檢查和都重算一次；送給同一個網段的寫對方的 MAC，其他的寫閘道的；
           10.0.2.2 與 .3 的每一問都剛好有一答，識別碼、序號、內容一模一樣。

  Step 33  每一個 UDP 檢查和都連同假的標頭重算；我們的 port 在 49152 以上。

用法：python3 scripts/pcap-check.py build/net.pcap [ping | dns]
      加上 ping：檢查的是 tests/ping.keys 那一次開機，多看 shell 裡每個 ping 送了幾次、有沒有真的同時跑
      加上 dns：檢查的是 tests/dns.keys 那一次開機，多看每個名字問了幾次、重送有沒有換識別碼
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


def check_arp(pkts, lost_times):
    """Step 31：kernel 自己組的 ARP；.99 前後問了 lost_times 輪。回傳（錯誤, 說明）"""
    bad, asks, answers, ours = [], {}, {}, []   # answers：別人回答我們，而且說的 MAC 是對的
    for i, (t, p) in enumerate(pkts, 1):
        if p[12:14] != b"\x08\x06":
            if p[6:12] == OUR_MAC and p[12:14] != b"\x08\x00":
                bad.append(f"我們送了一個不認得的封包（類型 {p[12:14].hex()}）")
            continue
        fixed, op = p[14:20], int.from_bytes(p[20:22], "big")
        smac, sip, tmac, tip = p[22:28], ip(p[28:32]), p[32:38], ip(p[38:42])
        if fixed != bytes.fromhex("000108000604") or op not in (1, 2) or p[6:12] != smac:
            bad.append(f"ARP 第 {i} 個：固定的欄位不對：{p[:42].hex(' ', 2)}")
        elif p[6:12] != OUR_MAC:
            if op == 1:
                continue                                       # 別人在問：正常，和我們問到了沒有關係
            if p[:6] != OUR_MAC or tmac != OUR_MAC or tip != OUR_IP or smac != mac_of(sip):
                bad.append(f"ARP 第 {i} 個：{sip} 的回答不對：{p[:42].hex(' ', 2)}")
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
        t = asks.get(who, [])
        if not t or answers.get(who) != len(t) or any(b - a < 50 for a, b in zip(t, t[1:])):   # 答案記 60 秒，之後才會再問
            bad.append(f"{who} 應該問一次、答一次（60 秒內不再問），實際問 {len(t)} 次、答 {answers.get(who, 0)} 次")
    lost = asks.get("10.0.2.99", [])
    # kernel 用自己的 tick 量過剛好 3 秒；這裡是主機的時鐘，機器忙的時候會差很多，所以放得寬
    gaps = [b - a for i, (a, b) in enumerate(zip(lost, lost[1:])) if i % 3 != 2]
    if len(lost) != 3 * lost_times or not all(0.5 < g < 3 for g in gaps):
        bad.append(f"10.0.2.99 應該每秒問一次、共 {3 * lost_times} 次，實際 {len(lost)} 次，間隔 {[round(g, 2) for g in gaps]}")
    # 第二個是自稱 10.0.2.2 的人（自我測試塞的）：照樣回答他，但是沒有把閘道換掉
    if ours != [("10.0.2.77", "02:00:00:00:00:77"), ("10.0.2.2", "02:00:00:00:00:77")]:
        bad.append(f"我們應該只回答過 10.0.2.77 與自稱 10.0.2.2 的人，實際 {ours}")
    if len(asks.get("10.0.2.88", [])) != 2:
        bad.append(f"10.0.2.88 ping 我們：不知道他是誰問一次、答案太舊再問一次，實際 {len(asks.get('10.0.2.88', []))} 次")
    return bad, f"10.0.2.2 與 .3 都問到了，.99 問 {len(lost)} 次沒有人答，回答了 .77"


def checksum(b):
    """整段（連檢查和一起）加完、取反：對的話是 0"""
    b += b"\0" * (len(b) % 2)
    total = sum(struct.unpack(f">{len(b) // 2}H", b))
    while total >> 16:
        total = (total & 0xFFFF) + (total >> 16)
    return ~total & 0xFFFF


def mac_of(dst):
    """封包最後要給 dst，這一段應該先交給誰"""
    if not dst.startswith("10.0.2."):
        dst = "10.0.2.2"
    return bytes.fromhex("0200000000" + dst[-2:]) if dst in ("10.0.2.77", "10.0.2.88") else bytes([0x52, 0x55, 10, 0, 2, int(dst.split(".")[3])])


def ip_packets(pkts):
    """[(時間, 是不是我們送的, 對方, IP 協定, 內容), …]，順便檢查標頭。回傳（錯誤, 封包）"""
    bad, out = [], []
    for i, (t, p) in enumerate(pkts, 1):
        if p[12:14] != b"\x08\x00":
            continue
        h, mine = p[14:34], p[6:12] == OUR_MAC
        total, src, dst = int.from_bytes(h[2:4], "big"), ip(h[12:16]), ip(h[16:20])
        if h[0] != 0x45 or checksum(h) != 0 or total > len(p) - 14:
            bad.append(f"第 {i} 個：IP 標頭不對：{h.hex(' ', 2)}")
        elif mine and (src != OUR_IP or h[8] != 64 or h[6:8] != b"\0\0" or p[:6] != mac_of(dst)):
            bad.append(f"第 {i} 個：送給 {dst} 的封包不對：MAC {p[:6].hex(':')}，IP 標頭 {h.hex(' ', 2)}")
        elif not mine and dst != OUR_IP:
            bad.append(f"第 {i} 個：有人送給 {dst}")
        elif mine and h[9] not in (1, 17):
            bad.append(f"第 {i} 個：我們送給 {dst} 的封包，協定是 {h[9]}，kernel 只會 ICMP 與 UDP")
        else:
            out.append((t, mine, dst if mine else src, h[9], p[34:14 + total]))
    return bad, out


def check_ping(pkts):
    """Step 32：回傳（錯誤, 說明, {識別碼: (對方, 內容長度, [送出的時間])}）"""
    bad, packets = ip_packets(pkts)
    open_, runs, asked, answered, ours = {}, {}, 0, 0, []
    for t, mine, who, proto, d in packets:
        if proto != 1:
            continue
        if checksum(d) != 0:
            bad.append(f"和 {who} 之間有一個 ICMP 檢查和不對：{d[:16].hex(' ', 2)}")
            continue
        key = (who, d[4:])                       # 識別碼、序號、內容
        if mine and d[0] == 8:
            asked += 1
            open_[key] = open_.get(key, 0) + 1
            runs.setdefault(d[4:6].hex(), (who, len(d) - 8, []))[2].append(t)
        elif mine:
            ours.append((who, d))
        elif d[0] == 0:
            if not open_.get(key):
                bad.append(f"{who} 回了一個我們沒問過的：{d[:16].hex(' ', 2)}")
            else:
                open_[key] -= 1
                answered += 1
    left = [k[0] for k, n in open_.items() for _ in range(n) if k[0].startswith("10.0.2.")]
    if left:
        bad.append(f"有 {len(left)} 個 ping 沒有回應：{sorted(set(left))}")
    if not any(k[0] == "192.0.2.1" for k in open_):
        bad.append("沒有看到送給 192.0.2.1（外面的網段）的封包")
    if [who for who, _ in ours] != ["10.0.2.77", "10.0.2.88", "10.0.2.88"] or any(d[:1] + d[4:] != b"\0\x77\x77\0\3abcde" for _, d in ours):
        bad.append(f"我們應該回答 10.0.2.77 一次、.88 兩次，內容照抄，實際 {ours}")
    return bad, f"ping：{asked} 問 {answered} 答，回答了 .77 與 .88", runs


def check_udp(pkts):
    """Step 33：檢查和與 port。回傳（錯誤, [(時間, 我們的 port, 內容), …] 我們送的）"""
    bad, sent = [], []
    for t, mine, who, proto, d in ip_packets(pkts)[1]:
        if proto != 17:
            continue
        sport, dport, n, total = struct.unpack(">HHHH", d[:8])
        src, dst = (OUR_IP, who) if mine else (who, OUR_IP)
        fake = bytes(int(x) for x in (src + "." + dst).split(".")) + bytes([0, 17]) + d[4:6]
        if n != len(d) or (total == 0 and mine) or (total and checksum(fake + d) != 0):
            bad.append(f"和 {who} 之間有一個 UDP 封包不對：長度 {n}（實際 {len(d)}），檢查和 {total:04x}")
        elif mine and sport < 49152:
            bad.append(f"我們用了 port {sport}")
        elif mine:
            sent.append((t, sport, d[8:]))
    return bad, sent


def check_names(sent):
    """tests/dns.keys：每個名字問了幾次、重送時 port 與內容（連識別碼）一不一樣、隔多久"""
    asks, bad = {}, []
    for t, port, d in sent:
        name, at = [], 12
        while at < len(d) and d[at]:
            name.append(d[at + 1:at + 1 + d[at]].decode("ascii", "replace"))
            at += 1 + d[at]
        asks.setdefault((".".join(name), port), []).append((t, d))
    times = {}
    for (name, _), tries in asks.items():
        times.setdefault(name, []).append(len(tries))
        if any(d[at + 1:] != b"\0\1\0\1" for _, d in tries for at in [d.index(0, 12)]):
            bad.append(f"{name}：問的不是 A、IN：{tries[0][1][-4:].hex(' ')}")
        if any(d != tries[0][1] for _, d in tries):
            bad.append(f"{name}：重送的內容和第一次不一樣")
        if any(not 1 < b[0] - a[0] < 6 for a, b in zip(tries, tries[1:])):
            bad.append(f"{name}：應該隔 2 秒才重送")
    names = "plain alias swapped slow late wrongid nosuch noaddr refused toolong loop circle cut empty silent slow2 other gateway".split()
    want = {n + ".test": [1] for n in names}
    want.update({"slow.test": [2], "late.test": [2], "slow2.test": [2], "silent.test": [3], "plain.test": [1, 1], "nosuch.test": [1, 1],
                 "a.test": [1, 1, 1], "bb.test": [1, 1], "ccc.test": [1, 1]})
    # 專門測重送的要剛好；其他的本來一次就夠，但主機卡住兩秒的話會多問，那不是錯
    exact = ("slow.test", "late.test", "slow2.test", "silent.test")
    if set(times) != set(want) or any(len(t) != len(want[n]) or (t != want[n] if n in exact else max(t) > 3) for n, t in times.items()):
        bad.append(f"每個名字問的次數應該是 {want}，實際 {times}")
    ports = [p for _, p in asks]
    if len(set(ports)) != len(ports):
        bad.append(f"兩次查詢用了同一個 port：{sorted(ports)}")
    return bad, f"；{len(asks)} 次查詢，共 {len(sent)} 個 UDP 詢問，重送的都沒換識別碼"


def check_shell(runs):
    """tests/ping.keys：56 bytes 的是 shell 裡的 ping，照順序"""
    got = [(who, len(t)) for who, n, t in runs.values() if n == 56]
    want = [("10.0.2.2", 4), ("10.0.2.2", 4), ("10.0.2.3", 4), ("10.0.2.2", 2), ("10.0.2.3", 4)]
    # 按了 Ctrl+C 的那一個：機器很忙的話按鍵晚到，可能送到第 3 個。不到 4 個就是真的被打斷了
    if sorted((who, 2 if n == 3 else n) for who, n in got) != sorted(want):
        return [f"shell 裡的 ping 應該是 {want}，實際 {got}"], ""
    a, b = [t for _, n, t in runs.values() if n == 56][1:3]
    if not (a[0] < b[-1] and b[0] < a[-1]):
        return ["管線裡的兩個 ping 沒有同時跑"], ""
    return [], "；shell 裡的 5 個 ping 次數都對，其中兩個同時跑"


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "build/net.pcap"
    try:
        pkts = packets(path)
    except (OSError, ValueError) as e:
        print(f"FAIL: {e}")
        return 1
    bad, used = check_rounds(pkts)
    shell = "ping" in sys.argv[2:]
    more, arp = check_arp(pkts[used:], 2 if shell else 1)
    bad += more
    more, ping, runs = check_ping(pkts[used:])
    bad += more
    more, sent = check_udp(pkts[used:])
    bad += more
    if "dns" in sys.argv[2:]:
        more, names = check_names(sent)
        bad += more
        ping += names
    if shell and sent:
        bad.append(f"沒有人查名字，線上卻有 {len(sent)} 個 UDP 封包：打錯的位址拿去問 DNS 了")
    if shell and not bad:
        bad, more = check_shell(runs)
        ping += more
    for line in bad[:10]:
        print("FAIL:", line)
    if not bad:
        print(f"PASS: {path} 有 {len(pkts)} 個封包：{ROUNDS} 組一問一答；ARP：{arp}；{ping}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
