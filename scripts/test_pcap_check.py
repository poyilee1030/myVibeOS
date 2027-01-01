#!/usr/bin/env python3
"""test_pcap_check.py — pcap-check.py 自己抓不抓得到錯（階段八補審）。

拿一次開機真的錄到的封包，一次改壞一個地方，看它有沒有變紅；最後一種是加一個沒有錯的封包，要維持綠。
用法：python3 scripts/test_pcap_check.py build/net.pcap
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).parent
OURS = bytes.fromhex("525400123456")


def load(path):
    data = Path(path).read_bytes()
    at, out = 24, []
    while at + 16 <= len(data):
        n = struct.unpack("<I", data[at + 8:at + 12])[0]
        out.append((data[at:at + 8], data[at + 16:at + 16 + n]))
        at += 16 + n
    return data[:24], out


def verdict(head, pkts):
    with tempfile.NamedTemporaryFile(suffix=".pcap") as f:
        f.write(head + b"".join(t + struct.pack("<II", len(p), len(p)) + p for t, p in pkts))
        f.flush()
        r = subprocess.run([sys.executable, HERE / "pcap-check.py", f.name], capture_output=True, text=True)
        return r.returncode, r.stdout.strip().splitlines()[0]


def is_reply_from_dns(p):
    return p[12:14] == b"\x08\x06" and p[20:22] == b"\0\2" and p[28:32] == bytes([10, 0, 2, 3])


def our_ping(p):
    return p[6:12] == OURS and p[12:14] == b"\x08\0" and p[23] == 1


def with_protocol(p, proto):
    h = bytearray(p[14:34])
    h[9], h[10:12] = proto, b"\0\0"
    total = sum(struct.unpack(">10H", h))
    while total >> 16:
        total = (total & 0xFFFF) + (total >> 16)
    h[10:12] = struct.pack(">H", ~total & 0xFFFF)
    return p[:14] + bytes(h) + p[34:]


def main():
    head, pkts = load(sys.argv[1])
    dns = next(i for i, (_, p) in enumerate(pkts) if is_reply_from_dns(p))
    ping = next(i for i, (_, p) in enumerate(pkts) if our_ping(p))
    t, p = pkts[dns]
    asks_us = b"\xff" * 6 + p[6:20] + b"\0\1" + p[22:32] + bytes(6) + p[38:]

    def replaced(new):
        return pkts[:dns] + [(t, new)] + pkts[dns + 1:]
    cases = [
        ("原本的封包", pkts, 0),
        ("10.0.2.3 沒有回答，只有它自己的一個問題", replaced(asks_us), 1),
        ("10.0.2.3 的回答裡是別人的 MAC", replaced(p[:6] + OURS[:5] + b"\x99" + p[12:22] + OURS[:5] + b"\x99" + p[28:]), 1),
        ("10.0.2.3 的回答是寄給別人的", replaced(p[:38] + bytes([10, 0, 2, 16]) + p[42:]), 1),
        ("我們多送了一個協定是 89 的 IP 封包", pkts[:ping] + [(pkts[ping][0], with_protocol(pkts[ping][1], 89))] + pkts[ping:], 1),
        ("別的機器正常地問我們是誰", pkts[:dns + 1] + [(t, asks_us)] + pkts[dns + 1:], 0),
    ]
    wrong = 0
    for name, case, want in cases:
        got, line = verdict(head, case)
        wrong += got != want
        print(f"{'ok  ' if got == want else 'FAIL'} {name}：應該{'紅' if want else '綠'}，{line[:90]}")
    print("FAIL" if wrong else f"PASS: {len(cases)} 種都對")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
