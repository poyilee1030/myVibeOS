#!/usr/bin/env python3
"""dns-stub.py — 測試用的假 DNS（Step 33）。

真的名稱伺服器要看主機的網路，而且不會故意出錯。這支只聽 127.0.0.1，照名字給固定的回答，好的壞的都有。
QEMU 的 user 網路會把客機送到 10.0.2.2:PORT 的 UDP 轉到這裡。

用法：python3 scripts/dns-stub.py [-p PORT] 指令 參數…
      開好伺服器、跑那個指令、把它的結束碼原樣傳回去；指令結束，伺服器就跟著結束。
      不給指令就一直開著（Ctrl+C 結束），可以配 make run-curses 手動玩：shell 裡先打 echo 10.0.2.2 10053 > dns.txt

每收到一個問題就在 build/dns-stub.log 記一行：第幾次、識別碼、名字。
"""
import argparse
import socket
import struct
import subprocess
import sys
import threading
from pathlib import Path

PORT = 10053
ADDRESS = {"plain.test": "192.0.2.10", "gateway.test": "10.0.2.2", "slow.test": "192.0.2.30", "late.test": "192.0.2.31",
           "wrongid.test": "192.0.2.32", "other.test": "192.0.2.33", "slow2.test": "192.0.2.34",
           "a.test": "192.0.2.1", "bb.test": "192.0.2.2", "ccc.test": "192.0.2.3"}


def name_bytes(name):
    return b"".join(bytes([len(x)]) + x.encode() for x in name.split(".")) + b"\0"


def record(owner, kind, data):
    return owner + struct.pack(">HHIH", kind, 1, 60, len(data)) + data


def a(owner, address):
    return record(owner, 1, bytes(int(x) for x in address.split(".")))


def reply(query, records=(), code=0, count=None, new_id=None):
    head = struct.pack(">HHHHHH", new_id if new_id is not None else struct.unpack(">H", query[:2])[0],
                       0x8180 | code, 1, len(records) if count is None else count, 0, 0)
    return head + query[12:] + b"".join(records)


def answers(name, times, query):
    """這一次要寄回去的封包（可以是 0 個、好幾個）。名字從位移 12 開始，所以 c0 0c 就是「問的那個名字」"""
    me, end = b"\xc0\x0c", len(query)
    if name == "alias.test":                              # 本名是 real.test：它的 .test 用指標指回問題裡的
        real = b"\x04real" + struct.pack(">H", 0xC000 | (12 + len("alias") + 1))
        return [reply(query, [record(me, 5, real), a(struct.pack(">H", 0xC000 | (end + 12)), "192.0.2.20")])]
    if name == "swapped.test":                            # 位址排在 CNAME 前面
        return [reply(query, [a(name_bytes("real.test"), "192.0.2.21"), record(me, 5, name_bytes("real.test"))])]
    if name == "nosuch.test":
        return [reply(query, code=3)]
    if name == "refused.test":
        return [reply(query, code=5)]
    if name == "toolong.test":                            # TC：放不下，請改用 TCP
        r = reply(query)
        return [r[:2] + bytes([r[2] | 2]) + r[3:]]
    if name == "noaddr.test":
        return [reply(query)]
    if name == "loop.test":                               # 指標指到自己
        return [reply(query, [a(struct.pack(">H", 0xC000 | end), "192.0.2.66")])]
    if name == "circle.test":                             # 本名的本名是自己
        return [reply(query, [record(me, 5, name_bytes("round.test")), record(name_bytes("round.test"), 5, me)])]
    if name == "cut.test":                                # 說有 4 bytes 的位址，封包到這裡就沒了
        return [reply(query, [a(me, "192.0.2.66")])[:-3]]
    if name == "empty.test":                              # 說有 9 筆，其實一筆都沒有
        return [reply(query, count=9)]
    if name in ("slow.test", "slow2.test"):                             # 第一次不回：要會重送
        return [reply(query, [a(me, ADDRESS[name])])] if times > 1 else []
    if name == "late.test":                               # 第一次的回答等到第二次問了才寄：重送時不能換識別碼
        answers.first = getattr(answers, "first", None) or query
        return [reply(answers.first, [a(me, ADDRESS[name])])] if times > 1 else []
    if name == "wrongid.test":                            # 先來一個識別碼不對的，再來一個問題不對的
        wrong = struct.unpack(">H", query[:2])[0] ^ 1
        other = query[:12] + name_bytes("wrongiq.test") + query[-4:]
        return [reply(query, [a(me, "192.0.2.66")], new_id=wrong), reply(other, [a(me, "192.0.2.66")]),
                reply(query, [a(me, ADDRESS[name])])]
    if name in ADDRESS:
        return [reply(query, [a(me, ADDRESS[name])])]
    return []                                             # silent.test 與其他：永遠不回


def serve(sock, log):
    seen = {}
    while True:
        query, who = sock.recvfrom(2048)
        name, at = [], 12
        while at < len(query) and query[at]:
            name.append(query[at + 1:at + 1 + query[at]].decode("ascii", "replace"))
            at += 1 + query[at]
        name = ".".join(name).lower()
        seen[name] = seen.get(name, 0) + 1
        log.write(f"{seen[name]} {query[:2].hex()} {name}\n")
        log.flush()
        for packet in answers(name, seen[name], query):
            sock.sendto(packet, who)


def main():
    ap = argparse.ArgumentParser(description="測試用的假 DNS")
    ap.add_argument("-p", type=int, default=PORT)
    ap.add_argument("command", nargs=argparse.REMAINDER)
    args = ap.parse_args()
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.bind(("127.0.0.1", args.p))
    except OSError as e:
        print(f"ERROR: 127.0.0.1:{args.p} 開不了：{e}", file=sys.stderr)
        return 2
    Path("build").mkdir(exist_ok=True)
    log = open("build/dns-stub.log", "w", encoding="utf-8")
    threading.Thread(target=serve, args=(sock, log), daemon=True).start()
    try:
        return subprocess.call(args.command) if args.command else threading.Event().wait()
    except KeyboardInterrupt:
        return 130


if __name__ == "__main__":
    sys.exit(main())
