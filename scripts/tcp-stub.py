#!/usr/bin/env python3
"""tcp-stub.py — 測試用的 TCP 對手（Step 44）。

真的網站不會故意出錯，也不會等我們先關。這支只聽 127.0.0.1，每個 port 固定一種脾氣。
QEMU 的 user 網路把客機連到 10.0.2.2:PORT 的 TCP 接到這裡。

  10080  接了就等，等對方先關
  10081  接了馬上關
  10082  接了，過 0.3 秒丟 RST（SO_LINGER 0）。馬上丟的話，QEMU 還沒跟客機說「連上了」就知道斷了，客機看到的是拒絕
  10083  沒有人在聽
  10084  接了之後反過來連 127.0.0.1:10088（QEMU 用 hostfwd 轉給客機的 port 80），記下看到什麼，再關

用法：python3 scripts/tcp-stub.py 指令 參數…
      開好、跑那個指令、把它的結束碼原樣傳回去。不給指令就一直開著（Ctrl+C 結束），可以配 make run 手動玩。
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


def talk(port, s):
    try:
        with s:
            s.settimeout(60)
            if port == WAIT:
                return f"they closed after {until_closed(s)} bytes"
            if port == RESET:
                time.sleep(0.3)
                s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
                return "reset"
            if port == CALL_BACK:
                return "called back: " + call_back()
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
    for port in (WAIT, CLOSE, RESET, CALL_BACK):
        s = socket.socket()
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
