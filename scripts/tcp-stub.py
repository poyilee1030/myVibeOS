#!/usr/bin/env python3
"""tcp-stub.py — 測試用的 TCP 對手（Step 44 到 46）。

真的網站不會故意出錯，也不會等我們先關。這支只聽 127.0.0.1，每個 port 固定一種脾氣。
QEMU 的 user 網路把客機連到 10.0.2.2:PORT 的 TCP 接到這裡。

  10080  接了就等，等對方先關
  10081  接了馬上關
  10082  接了，過 0.3 秒丟 RST（SO_LINGER 0）。馬上丟的話，QEMU 還沒跟客機說「連上了」就知道斷了，客機看到的是拒絕
  10083  沒有人在聽
  10084  接了之後反過來連 127.0.0.1:10088（QEMU 用 hostfwd 轉給客機的 port 80），記下看到什麼，再關
  10085  收到什麼就送回什麼，對方關了才關
  10086  先發呆 3 秒，再慢慢讀；讀到的對不對照 10089 的辦法回答
  10087  一連上就把 100000 bytes 塞過來，送完就關
  10090～10097、10100  和 10085 一樣；中間那條線各有各的壞法（scripts/bad-wire.py）
  10098  和 10086 一樣；線會弄丟「視窗打開了」
  10099  和 10080 一樣；線會斷掉
  10089  先收 4 bytes 的長度（低位在前），再收那麼多，回答一行：ok，或第幾個 byte 開始不對

資料的第 i 個 byte 是 pattern(i)：錯開一個封包、少一個 byte 都看得出來（user/tcp.c 有一份一樣的）。

用法：python3 scripts/tcp-stub.py 指令 參數…
      開好、跑那個指令、把它的結束碼原樣傳回去。不給指令就一直開著（Ctrl+C 結束），可以配 make run-curses 手動玩。
每條連線在 build/tcp-stub.log 記一行：port、最後怎麼了。
"""
import argparse
import socket
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

WAIT, CLOSE, RESET, CALL_BACK, FORWARDED = 10080, 10081, 10082, 10084, 10088
ECHO, SLOW, SOURCE, CHECK = 10085, 10086, 10087, 10089
BAD_WIRE, SLOW_TOO, CUT = range(10090, 10101), 10098, 10099


def pattern(n):
    return bytes((i * 31 + (i >> 8) * 17 + (i >> 16)) & 255 for i in range(n))


def until_closed(s):
    """讀到對方關掉為止；回傳總共收到幾個 byte"""
    n = 0
    while True:
        got = s.recv(65536)
        if not got:
            return n
        n += len(got)


def call_back():
    try:
        with socket.create_connection(("127.0.0.1", FORWARDED), timeout=10) as s:
            return f"connected, then got {until_closed(s)} bytes and the end"
    except ConnectionResetError:
        return "connected, then reset"
    except OSError as e:
        return f"could not connect: {type(e).__name__}"


def echo(s):
    n = 0
    while got := s.recv(65536):
        s.sendall(got)
        n += len(got)
    return f"echoed {n} bytes"


def check(s, slow):
    """收一份、核對、回答。slow：對方的 write 要等我們"""
    if slow:
        time.sleep(3)
    head = b""
    while len(head) < 4:
        head += s.recv(4 - len(head)) or b"????"
    size, data = struct.unpack("<I", head)[0], b""
    while len(data) < size:
        got = s.recv(20000 if slow else 65536)
        if not got:
            break
        data += got
        if slow:
            time.sleep(0.02)
    want = pattern(size)
    answer = "ok" if data == want else f"wrong from byte {next((i for i, (a, b) in enumerate(zip(data, want)) if a != b), len(data))}"
    s.sendall(answer.encode() + b"\n")
    return f"{len(data)} bytes: {answer}"


def talk(port, s):
    try:
        with s:
            s.settimeout(60)
            if port in (WAIT, CUT):
                return f"they closed after {until_closed(s)} bytes"
            if port == RESET:
                time.sleep(0.3)
                s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
                return "reset"
            if port == CALL_BACK:
                return "called back: " + call_back()
            if port in (CHECK, SLOW, SLOW_TOO):
                return check(s, port != CHECK)
            if port == ECHO or port in BAD_WIRE:
                return echo(s)
            if port == SOURCE:
                s.sendall(pattern(100000))
                return "sent 100000 bytes"
            return "closed at once"
    except OSError as e:
        return f"{type(e).__name__}"


def serve(port, listener, log):
    while True:
        s, _ = listener.accept()

        def one(s=s):
            line = f"{port} {talk(port, s)}\n"
            log.write(line)
            log.flush()
        threading.Thread(target=one, daemon=True).start()


def main():
    ap = argparse.ArgumentParser(description="測試用的 TCP 對手")
    ap.add_argument("command", nargs=argparse.REMAINDER)
    args = ap.parse_args()
    listeners = []
    for port in (WAIT, CLOSE, RESET, CALL_BACK, ECHO, SLOW, SOURCE, CHECK, *BAD_WIRE):
        s = socket.socket()
        if port in (SLOW, SLOW_TOO):
            s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)   # 主機這邊替它收著的越少，越早輪到客機等
        s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        try:
            s.bind(("127.0.0.1", port))
        except OSError as e:
            print(f"ERROR: 127.0.0.1:{port} 開不了：{e}", file=sys.stderr)
            return 2
        s.listen(16)
        listeners.append((port, s))
    Path("build").mkdir(exist_ok=True)
    log = open("build/tcp-stub.log", "w", encoding="utf-8")
    for port, s in listeners:
        threading.Thread(target=serve, args=(port, s, log), daemon=True).start()
    try:
        return subprocess.call(args.command) if args.command else threading.Event().wait()
    except KeyboardInterrupt:
        return 130


if __name__ == "__main__":
    sys.exit(main())
