#!/usr/bin/env python3
"""edit-test.py — 在主機上用隨機的按鍵測編輯器（Step 57）

用法：make edit-test，或 python3 scripts/edit-test.py build/host/edit_host build/host/vga_host [幾回] [種子]

  同一串按鍵給兩個編輯器：user/edit.c（配 tests/user/edit_host.c 的假 kernel），和下面用另一種方法寫的 Model
  （整個檔案是一個字串，游標是字串裡的位置）。存下來的檔案要一個 byte 都不差，畫面 24 列、狀態列與游標也要一樣。
  另外把隨機的 byte（很多半截的、亂寫的控制碼）給 kernel/vga.c 與 ansi.py，兩邊的畫面要一樣。
"""
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

from ansi import Screen

NAMED = {"up": "\033[A", "down": "\033[B", "right": "\033[C", "left": "\033[D", "home": "\033[H", "end": "\033[F", "del": "\033[3~",
         "pgup": "\033[5~", "pgdn": "\033[6~", "esc": "\033", "junk": "\033[9;9~", "back": "\b", "enter": "\n", "cut": "\x0b"}


def cols(line):
    """每個字從第幾格開始，最後一個是這一列有多寬"""
    at = [0]
    for c in line:
        at.append((at[-1] // 8 + 1) * 8 if c == "\t" else at[-1] + 1)
    return at


class Model:
    def __init__(self, text, line=1):
        self.t, self.at, self.want, self.top, self.left, self.changed = text, 0, None, 0, 0, False
        for _ in range(min(max(line, 1), text.count("\n") + 1) - 1):
            self.at = self.t.index("\n", self.at) + 1

    def where(self):
        y = self.t.count("\n", 0, self.at)
        return y, self.at - (self.t.rfind("\n", 0, self.at) + 1)

    def move(self, dy):
        lines, (y, x) = self.t.split("\n"), self.where()
        if self.want is None:
            self.want = cols(lines[y])[x]
        y = min(max(y + dy, 0), len(lines) - 1)
        x = max(i for i, c in enumerate(cols(lines[y])) if c <= self.want)
        self.at = sum(len(l) + 1 for l in lines[:y]) + x

    def put(self, a, b, s):
        if a != b or s:
            self.t, self.at, self.changed = self.t[:a] + s + self.t[b:], a + len(s), True

    def key(self, k):
        lines, (y, x) = self.t.split("\n"), self.where()
        start = self.at - x
        if k in ("up", "down", "pgup", "pgdn"):
            return self.move({"up": -1, "down": 1, "pgup": -23, "pgdn": 23}[k])
        if k in ("esc", "junk", "^C"):
            return
        self.want = None
        if k == "left": self.at = max(self.at - 1, 0)
        elif k == "right": self.at = min(self.at + 1, len(self.t))
        elif k == "home": self.at = start
        elif k == "end": self.at = start + len(lines[y])
        elif k == "back": self.put(max(self.at - 1, 0), self.at, "")
        elif k == "del": self.put(self.at, min(self.at + 1, len(self.t)), "")
        elif k == "cut":
            self.put(start, start + len(lines[y]) + (y < len(lines) - 1), "")
            self.at = start
        else: self.put(self.at, self.at, "\n" if k == "enter" else k)

    def find(self, word):
        k = self.t.find(word, self.at + 1)
        if k < 0:
            k = self.t.find(word)
        if k >= 0:
            self.at, self.want = k, None
        return k >= 0

    def draw(self):
        """畫面上 24 列與游標。捲動的規則：看不到游標才捲"""
        lines, (y, x) = self.t.split("\n"), self.where()
        col = cols(lines[y])[x]
        self.top = min(self.top, y) if y < self.top else max(self.top, y - 23)
        if not self.left <= col < self.left + 78:
            self.left = 0 if col < 78 else col - 39
        rows = []
        for l in lines[self.top:self.top + 24]:
            flat = l.replace("\r", "\x80").expandtabs(8)        # expandtabs 看到 \r 會從頭數
            flat = "".join(c if " " <= c <= "~" else "?" for c in flat)
            rows.append(flat[self.left:self.left + 78] + (">" if cols(l)[-2 if l else 0] >= self.left + 78 and l else ""))
        rows += [""] * (24 - len(rows))
        return rows, (col - self.left, y - self.top)


def separate(keys):
    """按鍵檔：一個鍵一段，編輯器每個鍵都會畫一次"""
    return b"".join(b"\0" if k == "^C" else bytes([len(k)]) + k.encode("latin-1") for k in (NAMED.get(k, k) for k in keys))


def together(keys, rnd):
    """隨機把幾個鍵併成一起到的一段。單獨的 Esc 後面一定要斷開，不然看起來像方向鍵"""
    out, now = b"", b""
    for k in keys:
        if k != "^C":
            now += NAMED.get(k, k).encode("latin-1")
        if now and (k in ("^C", "esc") or rnd.random() < 0.6 or len(now) > 200):
            out, now = out + bytes([len(now)]) + now, b""
        if k == "^C":
            out += b"\0"
    return out + (bytes([len(now)]) + now if now else b"")


TAIL = "\033[m\033[2J\033[H"                                # 離開的時候把畫面清乾淨


def run(host, d, raw, text=None, disk=-1, fail=-1, args=("f.txt",)):
    """回傳（結束碼, 離開之前的畫面）"""
    with open(f"{d}/keys", "wb") as f:
        f.write(raw)
    if text is not None:
        with open(f"{d}/f.txt", "wb") as f:
            f.write(text.encode("latin-1"))
    r = subprocess.run([os.path.abspath(host), "keys", str(disk), str(fail), *map(str, args)], cwd=d, capture_output=True, timeout=30)
    out = run.out = r.stdout.decode("latin-1")
    if r.returncode not in (0, 1):
        raise AssertionError(f"當掉了（{r.returncode}）：{r.stderr.decode(errors='replace')[:3000]}")
    if not out.endswith(TAIL):
        return r.returncode, r.stderr.decode("latin-1")
    return r.returncode, Screen().feed(out[:-len(TAIL)])


def read(d, name="f.txt"):
    with open(f"{d}/{name}", "rb") as f:
        return f.read().decode("latin-1")


def text_of(rnd):
    kind = rnd.randrange(8)
    if kind == 0: return ""
    if kind == 1: return "\n" * rnd.randrange(1, 4)
    body = []
    for _ in range(rnd.choice([1, 3, 20, 60, 200])):
        n = rnd.choice([0, 3, 10, 30, 77, 78, 79, 80, 200])
        body.append("".join(rnd.choice("abc  xy\tz;{}\x80\r") for _ in range(n)))
    return "\n".join(body) + rnd.choice(["", "\n"])


def one(host, seed):
    rnd = random.Random(seed)
    with tempfile.TemporaryDirectory() as d:
        text, line = text_of(rnd), rnd.choice([None, 1, 7, 99999])
        m, keys = Model(text, line or 1), []
        kinds = rnd.choice([["up", "down", "left", "right", "home", "end", "pgup", "pgdn"], ["a", "b", "\t", "}", "enter", "back", "del"],
                            list(NAMED) + list("abc \t") + ["^C"]])
        every = rnd.random() < 0.6                           # 湊在一起才畫的話，捲動的位置會不一樣，所以只有每個鍵都畫的才比畫面
        if every:
            m.draw()
        for _ in range(rnd.choice([1, 20, 150])):
            if rnd.random() < 0.03:
                word = rnd.choice(["a", "xy", "abc", "zz"])
                m.find(word)
                keys += ["\x06"] + ["back"] * 4 + list(word) + ["enter"]
            else:
                keys.append(rnd.choice(kinds))
                m.key(keys[-1])
            if every:
                m.draw()
        keys.append("\x13")
        code, s = run(host, d, separate(keys) if every else together(keys, rnd), text, args=("f.txt", line) if line else ("f.txt",))
        got = read(d)
        k = len(os.path.commonprefix([got, m.t]))
        assert got == m.t, f"存下來的檔案從第 {k} 個 byte 起不一樣\n  應該 {m.t[k:k + 60]!r}\n  是   {got[k:k + 60]!r}"
        assert sorted(os.listdir(d)) == ["f.txt", "keys"], f"多了檔案：{os.listdir(d)}"
        assert code == 1 and isinstance(s, Screen), "沒有把畫面收乾淨"
        status = "".join(s.rows[24])
        want = f"f.txt  line {m.where()[0] + 1} of {m.t.count(chr(10)) + 1}  saved, bytes: {len(m.t)} "
        assert status.startswith(want) and all(s.reverse[24]), f"狀態列是 {status!r}，應該 {want!r}"
        if every:
            rows, at = m.draw()
            for i, want in enumerate(rows):
                assert "".join(s.rows[i]).rstrip() == want.rstrip() and not any(s.reverse[i]), f"第 {i} 列\n  應該 {want!r}\n  是   {''.join(s.rows[i])!r}"
            assert (s.x, s.y) == at, f"游標在 {(s.x, s.y)}，應該 {at}"


def special(host):
    """隨機按不到的情況"""
    SAVE, QUIT = "\x13", "\x11"

    def case(what, keys, want, text="one\ntwo\n", status=None, code=None, files=("f.txt", "keys"), check="f.txt", said=None, **more):
        with tempfile.TemporaryDirectory() as d:
            got_code, s = run(host, d, separate(keys), text, **more)
            got = read(d, check) if want is not None else None
            last = "".join(s.rows[24]) if isinstance(s, Screen) else s
            assert got == want, f"{what}：檔案是 {got!r}"
            assert status is None or status in last, f"{what}：狀態列是 {last!r}"
            assert said is None or said in run.out, f"{what}：沒有說 {said!r}"
            assert code is None or code == got_code, f"{what}：結束碼 {got_code}"
            assert sorted(os.listdir(d)) == sorted(files), f"{what}：檔案有 {os.listdir(d)}"

    case("沒有改就離開", [QUIT], "one\ntwo\n", code=0)
    case("改了，離開時說不存", ["X", QUIT, "x", "n"], "one\ntwo\n", code=0)
    case("改了，離開時說要存", ["X", QUIT, "y"], "Xone\ntwo\n", code=0)
    case("改了，按 Esc 留下來", ["X", QUIT, "esc", "Y", SAVE, QUIT], "XYone\ntwo\n", code=0)
    case("標準輸入沒有了", ["X"], "one\ntwo\n", status="f.txt (changed)  line 1 of 3", code=1)
    case("Ctrl+C", ["X", "^C"], "one\ntwo\n", status="^C does nothing here", code=1)
    case("Ctrl+C 之後還能存", ["X", "^C", SAVE, QUIT], "Xone\ntwo\n", code=0)
    case("新的檔案", ["a", "enter", SAVE, QUIT], "a\n", text=None, code=0)
    case("新的檔案，沒有存", [QUIT], None, text=None, code=0, files=["keys"])
    case("硬碟滿了", ["X", SAVE], "one\ntwo\n", disk=3, status="(changed)  line 1 of 3  NOT SAVED: the disk is full")
    case("硬碟滿了，離開時說要存", ["X", QUIT, "y"], "one\ntwo\n", disk=3, status="NOT SAVED", code=1)
    case("大檔，滿在第二個 4 KB", ["X", SAVE], "a" * 79 + "\n" + "b\n" * 4000, text="a" * 79 + "\n" + "b\n" * 4000, disk=5000, status="NOT SAVED")
    case("名字不行，換一個", ["a", SAVE, "esc", SAVE, "g", ".", "c", "enter", QUIT], "a", text=None, args=("f.long",), check="g.c", files=["g.c", "keys"], code=0)
    case("沒有名字", ["a", SAVE, "g", "x", "back", "enter"], "a", text=None, args=(), check="g", files=["g", "keys"], status="g  line 1 of 1  saved, bytes: 1")
    case("換的名字已經有了：不要", ["a", SAVE, "f", ".", "t", "x", "t", "enter", "n", "esc"], "one\ntwo\n", args=(), status="not saved")
    case("換的名字已經有了：換掉", ["a", SAVE, "f", ".", "t", "x", "t", "enter", "y"], "a", args=(), status="saved, bytes: 1")
    case("找不到", ["\x06", "q", "enter"], "one\ntwo\n", status="not found: q")
    case("找字按 Esc", ["\x06", "t", "esc", "X", SAVE], "Xone\ntwo\n")
    case("參數太多", [], "one\ntwo\n", args=("f.txt", 1, 2), code=1)
    case("問話的時候 Ctrl+C，不會晚一個鍵才說", ["\x06", "^C", "t", "enter", "right"], "one\ntwo\n", status="^S save")
    case("硬碟滿了，同時又按了別的", ["X", SAVE + "\033[C"], "one\ntwo\n", disk=3, status="^S save", said="NOT SAVED: the disk is full")
    long = "a" * 50 + "/f.txt"
    for name, want in ((long, "...aaaaaaa/f.txt (changed)  line 1 of 1  NOT SAVED: the disk is full"), ("b" * 62 + "/f", "That path is too long. Save as:")):
        with tempfile.TemporaryDirectory() as d:
            os.mkdir(d + "/" + os.path.dirname(name))
            code, s = run(host, d, separate(["X", SAVE]), disk=0, args=(name,))
            assert want in run.out, f"長的路徑：沒有說 {want!r}"
    for n in (40, 60):                                       # 問話的答案太長：看得到最後打的
        case("長的答案", ["a", SAVE] + list("x" * n + "yz"), None, text=None, args=(), files=["keys"], said="Save as: " + ("x" * 78)[:min(n, 67)] + "yz")
    with tempfile.TemporaryDirectory() as d:                 # 上次斷電留下來的暫存檔：不能蓋掉，正在改的就是它也一樣
        for name, text in (("E7.TMP", "old"), ("E8.TMP", "older")):
            with open(f"{d}/{name}", "w") as f:
                f.write(text)
        run(host, d, separate(["X", SAVE]), "one\n")
        assert (read(d, "E7.TMP"), read(d, "E8.TMP"), read(d)) == ("old", "older", "Xone\n"), "蓋掉了別人的暫存檔"
        run(host, d, separate(["X", SAVE]), disk=2, args=("E7.TMP",))
        assert read(d, "E7.TMP") == "old", "正在改的檔案不見了"
        assert sorted(os.listdir(d)) == ["E7.TMP", "E8.TMP", "f.txt", "keys"], os.listdir(d)
    for fail in range(1, 14):                                # 第幾次要記憶體失敗：不能當掉，也不能把檔案弄壞
        keys = ["enter", "a", "down", "b", "up", "up", "end", "del", "enter", SAVE, QUIT, "n"]
        with tempfile.TemporaryDirectory() as d:
            code, s = run(host, d, separate(keys), "one\ntwo\n" + "x" * 30, fail=fail)
            got = read(d)
            assert got.replace("\n", "").replace("a", "").replace("b", "") == "onetwo" + "x" * 30, f"第 {fail} 次 malloc 失敗：{got!r}"
            assert isinstance(s, Screen) or "not enough memory" in s, f"第 {fail} 次 malloc 失敗：{s!r}"


def garbage(vga, seed):
    """亂七八糟的輸出：主控台不能把游標弄到畫面外面，也要和 ansi.py 印得一樣"""
    rnd = random.Random(seed)
    pieces = ["\033", "\033[", "\033[K", "\033[2J", "\033[7m", "\033[m", "\033[0;7m", "\033[1m", "\033[H", "\033[?25l", "\033[999;999H", "\033[99999999999;3H", "\033[0;0H",
              "\033[;5H", "\033[3;4;5H", "\033[1K", "\033[J", "\n", "\r", "\b", "\t", "\f", "abc", "x" * 79, "\xff", "\0", "\033(B", "\033M", ";", "5", "H"]
    s = "".join(rnd.choice(pieces) if rnd.random() < 0.8 else f"\033[{rnd.randrange(30)};{rnd.randrange(90)}H" for _ in range(300))
    r = subprocess.run([os.path.abspath(vga)], input=s.encode("latin-1"), capture_output=True, timeout=20)
    assert r.returncode == 0, f"vga.c 出錯（{r.returncode}）：{r.stderr.decode(errors='replace')[:1000]}"
    *cells, x, y = r.stdout.split()
    want = Screen().feed(s)
    got = [int(c, 16) for c in cells]
    for i, c in enumerate(got):
        here = ord(want.rows[i // 80][i % 80]) | (0x7000 if want.reverse[i // 80][i % 80] else 0x0700)
        assert c == here, f"第 {i // 80} 列第 {i % 80} 格是 {c:04x}，應該 {here:04x}；輸出 {s!r}"
    assert (int(x), int(y)) == (want.x, want.y), f"游標在 {(int(x), int(y))}，應該 {(want.x, want.y)}"


def main():
    host, vga = sys.argv[1:3]
    rounds, first = int(sys.argv[3]) if len(sys.argv) > 3 else 2000, int(sys.argv[4]) if len(sys.argv) > 4 else 1
    special(host)

    def safe(seed):
        try:
            one(host, seed)
            garbage(vga, seed)
        except AssertionError as e:
            return f"種子 {seed}：{e}"

    with ThreadPoolExecutor(os.cpu_count() or 2) as ex:
        bad = [b for b in ex.map(safe, range(first, first + rounds)) if b]
    for b in bad[:3]:
        print("FAIL:", b)
    if bad:
        sys.exit(f"FAIL: {rounds} 回裡有 {len(bad)} 回不對")
    print(f"PASS: 編輯器：{rounds} 回隨機按鍵，檔案、畫面、游標都和另一份算的一樣；特別的情況與亂寫的控制碼也都對")


if __name__ == "__main__":
    main()
