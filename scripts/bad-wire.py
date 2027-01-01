#!/usr/bin/env python3
"""bad-wire.py — 一條會出事的網路線（Step 46）。

QEMU 的 user 網路從不掉封包，所以在網卡和它之間插一段自己的線：

    e1000 ── socket ══UDP══▶ 這支程式 ══UDP══▶ socket ── hub ── user 網路（libslirp，一份完整的 TCP）

每個 Ethernet 封包就是一個 UDP 封包。這支收下來，看它是哪一條 TCP 連線，照那個 port 的規矩丟掉、重複、晚點送，
其他的原樣交給另一邊。線的兩頭是什麼 TCP 都不用改，兩邊都以為對方在線上。

一個 port 一種壞法（都是 10.0.2.2 的；scripts/tcp-stub.py 在那裡聽）。「第一個」是每一條連線各算各的：
  10090  丟掉第一個 SYN               10091  丟掉第一個 SYN+ACK
  10092  丟掉我們第一個 FIN           10093  丟掉對方第一個 FIN
  10094  丟掉我們回答 FIN 的第一個 ACK（他會再送一次 FIN）
  10095  丟掉我們第一段資料           10096  丟掉對方第一段資料
  10097  丟掉我們的第 3 段，只丟一次：後面的還是會到，所以不用等到時間到
  10098  丟掉對方說「視窗打開了」的每一個封包，直到我們去問
  10099  送過 20 個封包之後，兩個方向都斷掉，再也不通
  10100  什麼都亂來：兩個方向各丟一成、重複一成、晚送一成（-s 是亂數種子）
  我們的 port 80（Step 48，外面連進來的）：也是什麼都亂來

用法：python3 scripts/bad-wire.py [-s 種子] 指令 參數…     （指令裡用 scripts/qemu-check.sh -n wire）
接線的四個 port 放在環境變數 BAD_WIRE。做了什麼記在 build/bad-wire.log。
"""
import argparse
import heapq
import os
import random
import select
import socket
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

FIN, SYN, RST, ACK = 1, 2, 4, 16
NO_SYN, NO_SYNACK, NO_FIN, NO_THEIR_FIN, NO_LAST_ACK, NO_DATA, NO_THEIR_DATA, NO_THIRD, NO_OPEN, CUT, MESSY = range(10090, 10101)
LATE = 0.03                            # 晚送：晚到後面好幾個封包先到


class Flow:
    """一條連線到目前為止發生過什麼"""
    def __init__(self):
        self.done = False              # 該丟的那一個丟過了
        self.packets = 0
        self.ours = 0                  # 我們送了幾段新的資料
        self.top = None                # 我們送到的最大序號
        self.their_fin = False
        self.shut = False              # 對方說過視窗 0，還沒有讓我們知道打開了


def parse(frame):
    """Ethernet 封包 →（我們的 port, 對方的 port, 旗標, 序號, 視窗, 資料長度），不是 TCP 就是 None"""
    if len(frame) < 54 or frame[12:14] != b"\x08\x00" or frame[23] != 6:
        return None
    ip = 14 + (frame[14] & 15) * 4
    total = struct.unpack(">H", frame[16:18])[0]
    sport, dport, seq = struct.unpack(">HHI", frame[ip:ip + 8])
    return sport, dport, frame[ip + 13], seq, struct.unpack(">H", frame[ip + 14:ip + 16])[0], 14 + total - ip - (frame[ip + 12] >> 4) * 4


class Wire:
    def __init__(self, seed, log):
        self.flows, self.log = {}, log
        self.dice = {True: random.Random(f"{seed} out"), False: random.Random(f"{seed} in")}   # 兩個方向各擲各的，才不會互相影響

    def fate(self, out, frame):
        """回傳要送幾次、各晚多久：[] = 丟掉，[0] = 照常"""
        t = parse(frame)
        if not t:
            return [0]
        a, b, flags, seq, window, n = t
        ours, port = (a, b) if out else (b, a)
        if ours == 80:
            return self.messy(out, t)
        if not NO_SYN <= port <= MESSY:
            return [0]
        if out and flags == SYN and self.flows.get((ours, port)) and self.flows[(ours, port)].packets > 1 and self.flows[(ours, port)].their_fin:
            del self.flows[(ours, port)]
        f = self.flows.setdefault((ours, port), Flow())
        f.packets += 1
        new = out and n > 0 and (f.top is None or (seq - f.top) & 0xFFFFFFFF < 1 << 31)
        if new:
            f.ours += 1
            f.top = (seq + n) & 0xFFFFFFFF
        answer = out and f.their_fin and flags == ACK and n == 0
        f.their_fin |= not out and bool(flags & FIN)
        if port == MESSY:
            return self.messy(out, t)
        if port == CUT:
            return self.say("cut", out, t, f.packets == 21) if f.packets > 20 else [0]
        if port == NO_OPEN:
            return self.hide_opening(f, out, t)
        hit = {NO_SYN: out and flags == SYN, NO_SYNACK: not out and flags & SYN, NO_FIN: out and flags & FIN,
               NO_THEIR_FIN: not out and flags & FIN, NO_LAST_ACK: answer, NO_DATA: out and n, NO_THEIR_DATA: not out and n,
               NO_THIRD: new and f.ours == 3}[port]
        if hit and not f.done:
            f.done = True
            return self.say("lost", out, t)
        return [0]

    def hide_opening(self, f, out, t):
        if out:
            if t[5] > 0 and f.shut:
                f.shut = False         # 我們去問了：從現在起讓他回答
            return [0]
        if t[4] == 0:
            f.shut = True
        elif f.shut:
            return self.say("lost", out, t)
        return [0]

    def messy(self, out, t):
        x = self.dice[out].random()
        if x < 0.1:
            return self.say("lost", out, t)
        if x < 0.2:
            self.say("twice", out, t)
            return [0, 0]
        if x < 0.3:
            self.say("late", out, t)
            return [LATE]
        return [0]

    def say(self, what, out, t, loud=True):
        if loud:
            names = "".join(n for bit, n in ((SYN, "S"), (FIN, "F"), (RST, "R"), (ACK, "A")) if t[2] & bit)
            self.log.write(f"{t[1] if out else t[0]} {what} {'->' if out else '<-'} {names} {t[5]} bytes\n")
            self.log.flush()
        return []


def carry(wire, near, far, to_guest, to_net, stop):
    """near 收客機送的、far 收外面送的；晚送的排在 heap 裡"""
    late, count = [], 0
    while not stop.is_set():
        wait = max(0, late[0][0] - time.monotonic()) if late else 0.2
        for s in select.select([near, far], [], [], wait)[0]:
            frame = s.recv(65536)
            out = s is near
            for delay in wire.fate(out, frame):
                count += 1
                heapq.heappush(late, (time.monotonic() + delay, count, out, frame))
        while late and late[0][0] <= time.monotonic():
            _, _, out, frame = heapq.heappop(late)
            (far if out else near).sendto(frame, to_net if out else to_guest)


def udp():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 22)
    s.bind(("127.0.0.1", 0))
    return s


def main():
    ap = argparse.ArgumentParser(description="一條會出事的網路線")
    ap.add_argument("-s", "--seed", default="1")
    ap.add_argument("command", nargs=argparse.REMAINDER)
    args = ap.parse_args()
    if not args.command:
        ap.error("要給一個指令")
    near, far, guest, net = udp(), udp(), udp(), udp()
    ports = [s.getsockname()[1] for s in (near, guest, far, net)]
    guest.close()                      # 這兩個是 QEMU 要聽的：只借號碼
    net.close()
    Path("build").mkdir(exist_ok=True)
    stop = threading.Event()
    with open("build/bad-wire.log", "w", encoding="utf-8") as log:
        t = threading.Thread(target=carry, args=(Wire(args.seed, log), near, far, ("127.0.0.1", ports[1]), ("127.0.0.1", ports[3]), stop))
        t.start()
        try:
            return subprocess.call(args.command, env={**os.environ, "BAD_WIRE": " ".join(map(str, ports))})
        except KeyboardInterrupt:
            return 130
        finally:
            stop.set()
            t.join()


if __name__ == "__main__":
    sys.exit(main())
