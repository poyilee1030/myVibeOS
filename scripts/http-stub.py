#!/usr/bin/env python3
"""http-stub.py — 測試用的網站（Step 47）。只聽 127.0.0.1；客機連 10.0.2.2 就到這裡。

  8000  真的網站：Python 內建的 http.server，給 build/www 底下的檔案（這支開始的時候做出來的）
          notes.txt  fs/NOTES.TXT 的原檔      empty  0 bytes
          mss        剛好三個滿的封包（4380）  big    100000 bytes，一行 50 個字
  8001  故意出怪招的網站，路徑決定哪一招：
          /drip     整個回應一次送 1 個 byte，中間停一下   /lie      說有 1000 bytes，只送 600 就關
          /cut      送 600 bytes 之後丟 RST                /gone     301，說要去哪裡
          /host     把收到的 Host 送回來                   /stall    送 100 bytes，之後不說話，也不關
          /talk     不是 HTTP                              /shut     什麼都不說就關

用法：python3 scripts/http-stub.py 指令 參數…      開好、跑那個指令、把它的結束碼原樣傳回去。
      不給指令就一直開著（Ctrl+C 結束），可以配 make run 手動玩：shell 裡打 get 10.0.2.2:8000/notes.txt
"""
import argparse
import functools
import http.server
import shutil
import socket
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

REAL, ODD = 8000, 8001
WWW = Path("build/www")


def make_files():
    WWW.mkdir(parents=True, exist_ok=True)
    shutil.copy("fs/NOTES.TXT", WWW / "notes.txt")
    (WWW / "empty").write_bytes(b"")
    (WWW / "mss").write_bytes(b"".join(b"%5d line of mss\n" % i for i in range(1000))[:4380])
    (WWW / "big").write_bytes(b"".join(b"%5d %s\n" % (i, b"0123456789" * 4 + b"abc") for i in range(2000)))


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


def odd(s):
    request = b""
    while b"\r\n\r\n" not in request:
        got = s.recv(4096)
        if not got:
            return
        request += got
    path = request.split()[1].decode("latin1")
    hosts = [x for x in request.split(b"\r\n") if x.lower().startswith(b"host:")]
    ok = b"HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n"
    if path == "/drip":
        for b in ok + b"Content-Length: 12\r\n\r\none\ntwo\nsix\n":
            s.sendall(bytes([b]))
            time.sleep(0.01)
    elif path == "/lie":
        s.sendall(ok + b"Content-Length: 1000\r\n\r\n" + b"x" * 600)
    elif path == "/cut":
        s.sendall(ok + b"\r\n" + b"x" * 600)
        time.sleep(0.3)
        s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    elif path == "/gone":
        s.sendall(b"HTTP/1.0 301 Moved Permanently\r\nLocation: http://10.0.2.2:8000/notes.txt\r\nContent-Length: 3\r\n\r\nno\n")
    elif path == "/host":
        s.sendall(ok + b"\r\n" + b"|".join(hosts) + b"\n")
    elif path == "/stall":
        s.sendall(ok + b"\r\n" + b"stalled\n")
        while s.recv(4096):            # 等對方關
            pass
    elif path == "/talk":
        s.sendall(b"220 mail server ready\r\n")


def serve_odd(listener):
    def one(s):
        with s:
            try:
                odd(s)
            except OSError:
                pass
    while True:
        threading.Thread(target=one, args=(listener.accept()[0],), daemon=True).start()


def main():
    ap = argparse.ArgumentParser(description="測試用的網站")
    ap.add_argument("command", nargs=argparse.REMAINDER)
    args = ap.parse_args()
    make_files()
    try:
        real = http.server.ThreadingHTTPServer(("127.0.0.1", REAL), functools.partial(Quiet, directory=str(WWW)))
        listener = socket.create_server(("127.0.0.1", ODD))
    except OSError as e:
        print(f"ERROR: 127.0.0.1:{REAL} 或 {ODD} 開不了：{e}", file=sys.stderr)
        return 2
    threading.Thread(target=real.serve_forever, daemon=True).start()
    threading.Thread(target=serve_odd, args=(listener,), daemon=True).start()
    try:
        return subprocess.call(args.command) if args.command else threading.Event().wait()
    except KeyboardInterrupt:
        return 130


if __name__ == "__main__":
    sys.exit(main())
