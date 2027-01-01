#!/usr/bin/env python3
"""web-check.py — 從主機這一邊逛 myVibeOS 的網站（Step 48）。

qemu-check.sh 在客機裡打字、開 HTTPD；這支同時在外面當客人，連 127.0.0.1:PORT（QEMU 的 hostfwd 轉給客機的 port 80）。
兩邊這樣說好先後：客機印出「waiting on port 80」這支就開始；這支做完一段就要一頁不存在的 /DONE-1、/DONE-2，
HTTPD 會印出來，tests/httpd.keys 在等那一行。

  第一段  每一個檔案用 curl 抓，和 fs/WWW 裡的一樣；大小寫、%xx、HEAD、當場算的那一頁；6 個一起抓；3 條不說話的連線
          之後還進得來；走不出 /WWW；太長、亂寫、說到一半、一次擠一個字、不收的客人，都不會把伺服器弄倒
  第二段  關掉再開一次（port 還有 TIME_WAIT），連續 200 次；之後連線表與行程表都乾淨

用法：python3 scripts/web-check.py [--bad | --only 哪一部分 | --show 路徑]… 指令 參數…    （指令裡要有 scripts/qemu-check.sh -f 18080:80）
      --bad：線會掉封包（在 scripts/bad-wire.py 底下），只做抓檔案的部分
      --only files|together|silent|bad：只做第一段的那一部分。--show /路徑：用 curl -i 抓，印出開頭幾行。都配 tests/httpd-loss.keys
結束碼：指令的，或 1 = 這一邊有不對的。看到什麼記在 build/web-check.log。
"""
import re
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path

PORT = 18080
wire = False
WWW = Path("fs/WWW")
BIG = Path("fs/NOTES.TXT").read_bytes() * 7        # tests/httpd.keys 在客機裡用 cat 做出來的 /WWW/BIG.TXT：比傳送環大
bad = []


def check(what, ok, saw=""):
    log.write(f"{'ok  ' if ok else 'FAIL'} {what} {'' if ok else saw!r}\n")
    log.flush()
    if not ok:
        bad.append(f"{what}：{str(saw)[:300]!r}")
    return ok


def curl(path, *more, timeout=30):
    """線會掉封包的時候：SYN 掉過，要求又掉了，QEMU 那邊要等 6 秒才再送，而 HTTPD 只等 5 秒就關。
    什麼都沒說就被關掉的（curl 的 52），瀏覽器會自己再連一次，這裡也是，最多兩次"""
    timeout = max(timeout, 60) if wire else timeout      # 連掉幾次的話，光等重送就要半分鐘
    for _ in range(3 if wire else 1):
        r = subprocess.run(["curl", "-sS", "--max-time", str(timeout), "--path-as-is", *more, f"http://127.0.0.1:{PORT}{path}"], capture_output=True)
        if r.returncode != 52:
            break
        log.write(f"     {path}：什麼都沒有就關了，再連一次\n")
    return r.stdout if r.returncode == 0 else b"curl: " + r.stderr


def status(path, *more):
    return curl(path, "-o", "/dev/null", "-w", "%{http_code} %{content_type} %{size_download}", *more).decode()


def dial(timeout=20):
    s = socket.create_connection(("127.0.0.1", PORT), timeout=timeout)
    return s


def rest(s):
    """讀到他關為止"""
    got = b""
    try:
        while True:
            b = s.recv(65536)
            if not b:
                return got
            got += b
    except OSError as e:
        return got + f"[{e}]".encode()


def say(raw, timeout=20):
    with dial(timeout) as s:
        s.sendall(raw)
        return rest(s)


def timed(f):
    t = time.monotonic()
    r = f()
    return r, time.monotonic() - t


def until_open(log_path, text, nth):
    """等客機第 nth 次印出 text"""
    while not over.is_set():
        try:
            if log_path.read_bytes().count(text) >= nth:
                return True
        except OSError:
            pass
        time.sleep(0.1)
    return False


def files():
    for f in sorted(WWW.iterdir()):
        got = curl(f"/{f.name}")
        check(f"/{f.name}", got == f.read_bytes(), got)
    check("/ 是首頁", (got := curl("/")) == (WWW / "INDEX.HTM").read_bytes(), got)
    check("/BIG.TXT", (got := curl("/BIG.TXT")) == BIG, got)


def together(n=6):
    got = [b""] * n
    def one(i):
        got[i] = curl("/BIG.TXT" if i % 2 else "/PATH.SVG", timeout=60)
    ts = [threading.Thread(target=one, args=(i,)) for i in range(n)]
    [t.start() for t in ts]
    [t.join() for t in ts]
    want = [(WWW / "PATH.SVG").read_bytes(), BIG]
    check(f"{n} 個一起抓", all(g == want[i % 2] for i, g in enumerate(got)), [len(g) for g in got])


def good_guests():
    files()
    check("檔名的大小寫", curl("/style.css") == (WWW / "STYLE.CSS").read_bytes())
    check("%xx 與 ?", curl("/%53TYLE.C%53s?v=2") == (WWW / "STYLE.CSS").read_bytes())
    for path, want in (("/", "200 text/html; charset=utf-8 862"), ("/HOW.TXT", "200 text/plain; charset=utf-8 838"), ("/STYLE.CSS", "200 text/css 581"),
                       ("/PATH.SVG", "200 image/svg+xml 1888")):
        code, _, size = want.rpartition(" ")[0], 0, (WWW / (path[1:] or "INDEX.HTM")).stat().st_size
        check(f"{path} 的種類與長度", (got := status(path)) == f"{code} {size}", got)
    head = say(b"HEAD /HOW.TXT HTTP/1.0\r\n\r\n").decode()
    check("HEAD 只有標頭", "200 OK" in head and f"Content-Length: {(WWW / 'HOW.TXT').stat().st_size}" in head and head.endswith("\r\n\r\n"), head)
    one, two = curl("/STATUS").decode(), curl("/status").decode()
    check("當場算的那一頁", "HTTPD.ELF" in one and "<td>80<td>10.0.2.2:" in one and "ESTABLISHED" in one and "<td>80<td><td>LISTEN" in one and one.endswith("</html>\n"), one)
    check("每次不一樣", one != two, two)
    together()


def silent_guests():
    quiet = [dial() for _ in range(3)]
    got, t = timed(lambda: curl("/"))
    check("3 條不說話的連線，第 4 條照樣拿得到", got == (WWW / "INDEX.HTM").read_bytes() and t < 3, (t, got))
    got, t = timed(lambda: [rest(s) for s in quiet])
    check("不說話的，過一下就關掉，什麼都不說", got == [b""] * 3 and t < 10, (t, got))
    with dial() as s:                              # 空行切成好幾次才到
        for piece in (b"GET /STYLE.CSS HTTP/1.1\r\nHost: x\r\n", b"\r", b"\n"):
            s.sendall(piece)
            time.sleep(0.3)
        check("空行切成好幾次到", (got := rest(s)).endswith((WWW / "STYLE.CSS").read_bytes()), got)
    with dial() as s:                              # 先開好、等一下才用的那一種
        time.sleep(2)
        s.sendall(b"GET /STYLE.CSS HTTP/1.1\r\nHost: x\r\n\r\n")
        check("晚一點才說的", rest(s).endswith((WWW / "STYLE.CSS").read_bytes()))


def bad_guests():
    for path in ("/../NOTES.TXT", "/WWW/../../NOTES.TXT", "/%2e%2e/NOTES.TXT", "/..%2fNOTES.TXT", "/%2e./NOTES.TXT", "/.", "/..", "//../NOTES.TXT", "/a/../../NOTES.TXT",
                 "/INDEX.HTM%00.TXT", "/%zz", "/%2", "/NOPE.HTM", "/NOTES.TXT", "/" + "A" * 300, "/STYLE.CSS/", "/%ff%fe", "/INDEX.HTM%20"):
        check(f"{path[:40]} 走不出去", (got := status(path)).startswith("404 text/html"), got)
    check("他要的頁名不會出現在說明裡", b"script" not in (got := curl("/<script>alert(1)</script>", "-g")), got)
    for what, raw, want in (("沒有 HTTP/", b"GET /\r\n\r\n", b"400"), ("沒有路徑", b"GET\r\n\r\n", b"400"), ("整個網址", b"GET http://a/ HTTP/1.0\r\n\r\n", b"400"),
                            ("一堆亂數", bytes(range(1, 256)).replace(b"\n", b"") + b"\n\n", b"400"), ("只有換行", b"\r\n\r\n", b"400"),
                            ("POST", b"POST / HTTP/1.1\r\nContent-Length: 3\r\n\r\nabc", b"501"), ("太長", b"GET / HTTP/1.1\r\nX: " + b"y" * 5000 + b"\r\n\r\n", b"431"),
                            ("太長很多", b"GET /" + b"z" * 60000, b"431"), ("只用 \\n", b"GET /STYLE.CSS HTTP/1.0\n\n", b"200")):
        got, t = timed(lambda: say_then_close(raw, want))
        check(f"{what}：{want.decode()}", got.startswith(b"HTTP/1.0 " + want), (t, got))
    got, t = timed(lambda: say(b"GET / HTTP/1.1\r\nHo"))
    check("說到一半就不說了：408", got.startswith(b"HTTP/1.0 408") and 4 < t < 15, (t, got))

    def drip():
        with dial() as s:
            s.settimeout(1)
            for _ in range(40):
                try:
                    s.sendall(b"x")
                    if b := s.recv(1000):
                        return b
                except TimeoutError:
                    pass
                except OSError as e:
                    return str(e).encode()
        return b"still there"
    got, t = timed(drip)
    check("一秒擠一個字：也有期限", got.startswith(b"HTTP/1.0 408") and t < 16, (t, got))
    with dial() as s:                              # 要了大檔案，看到一點就走
        s.sendall(b"GET /BIG.TXT HTTP/1.0\r\n\r\n")
        s.recv(10)
        s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b"\1\0\0\0\0\0\0\0")
    check("客人看到一半就走，伺服器還在", curl("/") == (WWW / "INDEX.HTM").read_bytes())


def say_then_close(raw, want):
    """像瀏覽器那樣：看到說好的長度就關"""
    with dial() as s:
        s.sendall(raw)
        got = b""
        while True:
            try:
                b = s.recv(65536)
            except OSError as e:
                return got + f"[{e}]".encode()
            got += b
            m = re.search(rb"Content-Length: (\d+)\r\n.*?\r\n\r\n", got, re.S)
            if not b or (m and len(got) >= m.end() + int(m[1])):
                return got


def many(n=200):
    want = [(f"/{f.name}", f.read_bytes()) for f in sorted(WWW.iterdir())]
    good = sum(curl(p) == w for p, w in (want[i % len(want)] for i in range(n)))
    check(f"連續 {n} 次", good == n, good)
    time.sleep(1)
    for _ in range(10):                            # fork 兩次的中間那個，有時候剛結束、還沒有人收
        page = curl("/STATUS").decode()
        if "zombie" not in page:
            break
    states = re.findall(r"<td>80<td>[^<]*<td>([A-Z_0-9]+)", page)
    check("之後的連線：聽的一條、自己一條，其他都在 TIME_WAIT", states.count("LISTEN") == 1 and states.count("ESTABLISHED") == 1
          and states.count("TIME_WAIT") == len(states) - 2, states)
    check("之後的行程：伺服器和正在回答的這一個", page.count("HTTPD.ELF") == 2 and "zombie" not in page, page)


def show(path, lines=40):
    got = curl(path, "-i").decode(errors="replace").replace("\r", "").split("\n")
    print(f"$ curl -i http://127.0.0.1:{PORT}{path}", *got[:lines], *["…"] * (len(got) > lines), "", sep="\n", flush=True)
    check(f"看了 {path}", True)


def guest(log_path, only, shown):
    """同時在逛的這一邊"""
    try:
        if not until_open(log_path, b"httpd: waiting on port 80", 1):
            return
        if only or shown:
            for part in only:
                {"files": good_guests, "silent": silent_guests, "bad": bad_guests, "together": together}[part]()
            for path in shown:
                show(path)
        elif wire:
            files()
            together()
        else:
            good_guests()
            silent_guests()
            bad_guests()
        status("/DONE-1")
        if wire or only or shown or not until_open(log_path, b"httpd: waiting on port 80", 2):
            return
        many()
        status("/DONE-2")
    except Exception as e:                         # 這一邊壞了也要說，而且客機還在等
        check("這支程式自己", False, repr(e))
        for i in (1, 2):
            status(f"/DONE-{i}")


def main():
    global wire
    args, only, shown = sys.argv[1:], [], []
    while args[:1] and args[0].startswith("--"):
        if args[0] == "--bad":
            wire = True
            args = args[1:]
        else:
            {"--only": only, "--show": shown}[args[0]].append(args[1])
            args = args[2:]
    if not args:
        sys.exit(__doc__)
    log_path = Path(args[args.index("-l") + 1] if "-l" in args else "build/serial.log")
    log_path.unlink(missing_ok=True)
    t = threading.Thread(target=guest, args=(log_path, only, shown))
    t.start()
    code = subprocess.call(args)
    over.set()
    t.join()
    for b in bad:
        print("FAIL: 從主機看：", b)
    done = sum(1 for line in open("build/web-check.log", encoding="utf-8") if line.startswith("ok"))
    if not bad:
        print(f"PASS: 從主機看，{done} 件事都對")
    return code or (1 if bad or not done else 0)


if __name__ == "__main__":
    Path("build").mkdir(exist_ok=True)
    over = threading.Event()
    log = open("build/web-check.log", "w", encoding="utf-8")
    sys.exit(main())
