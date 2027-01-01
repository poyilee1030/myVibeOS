#!/usr/bin/env python3
"""tcp-trace.py — 把 pcap 裡的 TCP 連線一條一條印出來，像 tcpdump（Step 44）。

-> 是我們送的，<- 是對方送的。序號從各自的起始序號算起，所以 SYN 是 0、SYN 之後的第一號是 1。
用法：python3 scripts/tcp-trace.py [-d] build/tcp.pcap [port] [第幾條]
      -d：資料也印出來，一行一行，當成文字（Step 47：看 HTTP 說了什麼）
      port：只看對方是（或我們是）這個 port 的；第幾條：符合的裡面只印這一條，從 1 數起
"""
import sys
from importlib import import_module
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
check = import_module("pcap-check")

FLAGS = ((2, "SYN"), (1, "FIN"), (4, "RST"), (16, "ACK"))


def connections(segments):
    """照四個號碼分開；同樣四個號碼再來一個 SYN（不是重送的）就是新的一條"""
    out, live = [], {}
    for s in segments:
        key = s[2:5]
        if key not in live or s[7] & 18 == 2 and s[1] == live[key][0][1] and s[5] != live[key][0][5]:
            live[key] = []
            out.append(live[key])
        live[key].append(s)
    return out


def show(c, text):
    start, first = c[0][0], {}
    print(f"10.0.2.15:{c[0][3]} 與 {c[0][2]}:{c[0][4]}")
    for t, mine, _, _, _, seq, ack, flags, window, data in c:
        if not flags & 4:
            first.setdefault(mine, seq)
        names = "+".join(n for bit, n in FLAGS if flags & bit)
        line = f"{t - start:8.3f} s {'->' if mine else '<-'} {names:8s} 序號 {(seq - first[mine]) & 0xFFFFFFFF if mine in first else seq}"
        if data:
            line += f"，{len(data)} bytes"
        if flags & 16:
            line += f"，確認 {(ack - first.get(not mine, 0)) & 0xFFFFFFFF}，視窗 {window}"
        print(line)
        if text and data:
            for row in data.decode("latin1").split("\n")[:12]:
                print("             | " + "".join(x if x.isprintable() else "\\r" if x == "\r" else "." for x in row))


def main():
    args = [x for x in sys.argv[1:] if x != "-d"]
    want = [int(x) for x in args[1:]]
    _, segments = check.tcp_segments(check.packets(args[0]))
    found = [c for c in connections(segments) if not want or want[0] in c[0][3:5]]
    for c in found[want[1] - 1:want[1]] if len(want) > 1 else found:
        show(c, "-d" in sys.argv)


if __name__ == "__main__":
    main()
