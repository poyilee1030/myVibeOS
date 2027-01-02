#!/usr/bin/env python3
"""cc-test.py — 在主機上測編譯器（Step 58）

用法：make cc-test，或 python3 scripts/cc-test.py build/host/cc_host [幾個亂數程式] [種子]

  編譯器照原樣在主機上編起來跑（tests/user/cc_host.c）。它的產物是 i386 的程式，主機是 x86 的 Linux 就跑得動，只是 system call 的
  號碼不一樣，檔案裡的段也要對齊 4 KB：linux() 把這兩件事改掉，其他的 byte 一個都不動。真的在 myVibeOS 裡跑的是 tests/cc.keys。
"""
import os
import random
import re
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor

import cc_gen

CC = None
ENV = {**os.environ, "ASAN_OPTIONS": "detect_leaks=0"}


def compile_(d, source, name="t.c", **more):
    """回傳（結束碼, 錯誤訊息, 產物或 None）"""
    with open(f"{d}/{name}", "wb") as f:
        f.write(source if isinstance(source, bytes) else source.encode())
    if os.path.exists(f"{d}/t.elf"):
        os.remove(f"{d}/t.elf")
    r = subprocess.run([CC, name, "t.elf"], cwd=d, capture_output=True, timeout=30, env={**ENV, **more})
    err = r.stderr.decode("utf-8", "replace")
    if r.returncode not in (0, 1) or r.stdout:
        raise AssertionError(f"編譯器當掉了（{r.returncode}）：{err[:2000]}")
    out = open(f"{d}/t.elf", "rb").read() if os.path.exists(f"{d}/t.elf") else None
    assert (r.returncode == 0) == (out is not None) == (err == ""), f"結束碼 {r.returncode}，產物 {'有' if out else '沒有'}，訊息 {err!r}"
    return r.returncode, err, out


def linux(elf):
    d = bytearray(elf)
    k = d.index(bytes.fromhex("89c3b800000000cd80"))          # 最開頭那一段的 exit：myVibeOS 是 0 號，Linux 是 1 號
    d[k + 3] = 1
    n = struct.unpack("<H", d[44:46])[0]
    segments, out = [list(struct.unpack("<8I", d[52 + 32 * i:84 + 32 * i])) for i in range(n)], bytearray()
    for s in segments:
        piece = d[s[1]:s[1] + s[4]]
        s[1], s[7] = len(out), 4096
        out += piece.ljust((len(piece) + 4095) // 4096 * 4096, b"\0")
    for i, s in enumerate(segments):
        out[52 + 32 * i:84 + 32 * i] = struct.pack("<8I", *s)
    return bytes(out)


def execute(d, elf, args=()):
    path = f"{d}/run"
    with open(path, "wb") as f:
        f.write(linux(elf))
    os.chmod(path, 0o755)
    r = subprocess.run([path, *args], capture_output=True, timeout=10)
    return r.returncode, r.stdout.decode("latin-1")


def for_linux(source):
    return source.replace("syscall(1, 1,", "syscall(4, 1,")       # write：myVibeOS 是 1 號，Linux 是 4 號


def check_elf(elf):
    """readelf 不能有抱怨，兩段不能共用一頁，都在使用者區裡"""
    with tempfile.NamedTemporaryFile(suffix=".elf") as f:
        f.write(elf)
        f.flush()
        r = subprocess.run(["readelf", "-h", "-l", "-W", f.name], capture_output=True, text=True, env={**os.environ, "LC_ALL": "C"})
    assert r.returncode == 0 and not r.stderr, f"readelf 抱怨：{r.stderr}"
    loads = [l.split() for l in r.stdout.splitlines() if l.split()[:1] == ["LOAD"]]
    spans = sorted((int(l[2], 16), int(l[2], 16) + int(l[5], 16)) for l in loads)
    assert all(0x40000000 <= a <= b <= 0x403E0000 for a, b in spans), spans
    assert all(b <= c & ~4095 for (_, b), (c, _) in zip(spans, spans[1:])), f"兩段共用一頁：{spans}"
    assert not any("W" in l[6] and "E" in l[6:8] for l in loads), "有一段又能寫又能執行"


# 寫錯的程式：（原始碼, 第幾行, 訊息裡要有的）。行號是人會去改的那一行
WRONG = [
    ("int main() {\n    return 1\n}\n", 2, "expected ';', found '}'"),
    ("int main() {\n    int a = 1;\n    a = a + ;\n}\n", 3, "expected an expression, found ';'"),
    ("int main() {\n    b = 1;\n}\n", 2, "there is no variable 'b'"),
    ("int main() {\n    int a;\n    int a;\n}\n", 3, "there is already a variable 'a' here"),
    ("int main() {\n    return f(1);\n}\n", 2, "there is no function 'f'"),
    ("int f(int a) { return a; }\nint main() {\n\n    return f(1, 2);\n}\n", 4, "wrong number of arguments for 'f'"),
    ("int f(int a);\nint main() {\n    return f(1);\n}\n", 3, "nobody wrote it: 'f'"),
    ("int f() { return 1; }\nint f() { return 2; }\nint main() { return 0; }\n", 2, "there are two functions 'f'"),
    ("int f(int a);\nint f() { return 2; }\nint main() { return 0; }\n", 2, "declared in a different way: 'f'"),
    ("int f() { return 1; }\n", 0, "there is no function 'main'"),
    ("", 0, "there is no function 'main'"),
    ("int main() {\n    1 = 2;\n}\n", 2, "only a variable can be on the left of '='"),
    ("int main() {\n    int a;\n    a + 1 = 2;\n}\n", 3, "only a variable can be on the left of '='"),
    ("int main() {\n    while (1 {\n    }\n}\n", 2, "expected ')', found '{'"),
    ("int main() {\n    if 1 return 2;\n}\n", 2, "expected '(', found '1'"),
    ("int main() {\n    return 0;\n", 2, "expected '}', found the end of the file"),
    ("int main() {\n    return 0;\n}\n}\n", 3, "expected a function or a variable, found '}'"),
    ("int main() {\n    syscall(1, 1, \"abc, 3);\n}\n", 2, "the string never ends"),
    ("int main() {\n    return 2147483648;\n}\n", 2, "the number is too big"),
    ("int main() {\n    return 010;\n}\n", 2, "a strange number: '010'"),
    ("int main() {\n    return \"\\x1000000041\";\n}\n", 2, "a character has only 8 bits"),
    ("int main() {\n    return \"\\400\";\n}\n", 2, "a character has only 8 bits"),
    ("int main() {\n    return 12ab;\n}\n", 2, "a strange number"),
    ("int main() {\n    return 1 @ 2;\n}\n", 2, "expected ';', found '@'"),
    ("int main() {\n    int i;\n    switch (i) { }\n}\n", 3, "does not know 'switch'"),
    ("struct a { int b; };\n", 1, "does not know 'struct'"),
    ("int main() {\n    int f() { return 1; }\n}\n", 2, "a function cannot be inside another one: 'f'"),
    ("int main(int a) {\n    return a;\n}\n", 1, "main has to be int main() or int main(int argc, char **argv)"),
    ("int main() {\n    return syscall(1, 2);\n}\n", 2, "wrong number of arguments for 'syscall'"),
    ("int syscall(int n) { return n; }\nint main() { return 0; }\n", 1, "the compiler already has 'syscall'"),
    ("int main() {\n    return \"\\q\";\n}\n", 2, "does not know '\\q'"),
    ("int main() {\n    if (1) int a;\n}\n", 2, "expected an expression, found 'int'"),
    ("int main() {\n    return f;\n}\n", 2, "there is no variable 'f'"),
    ("int main() {\n    return main(;\n}\n", 2, "expected an expression, found ';'"),
    ("int f(int a, int a) { return 1; }\nint main() { return 0; }\n", 1, "there is already a variable 'a' here"),
    ("int main() {\n    {\n        int b = 1;\n    }\n    return b;\n}\n", 5, "there is no variable 'b'"),
    ("int main() {\n    return " + "(" * 500 + "1" + ")" * 500 + ";\n}\n", 2, "too many ( or { inside each other"),
    ("int main() " + "{" * 500 + "}" * 500 + "\n", 1, "too many ( or { inside each other"),
    ("int main() { return " + "- " * 5000 + "1; }\n", 1, "too many ( or { inside each other"),
    ("int main() { int a; " + "a = " * 5000 + "1; }\n", 1, "too many ( or { inside each other"),
    ("int main() {\n    return 0; \x01\n}\n", 2, "a character that C does not use"),
    # Step 59：型別
    ("int main() {\n    int a;\n    char *p = a;\n}\n", 3, "expected 'char *', found int"),
    ("int main() {\n    char *p = \"a\";\n    int a = p;\n}\n", 3, "expected 'int', found char *"),
    ("int f(int *p) { return *p; }\nint main() {\n    int a;\n    return f(a);\n}\n", 4, "expected 'int *', found int"),
    ("int f(int *p) { return *p; }\nint main() {\n    char a;\n    return f(&a);\n}\n", 4, "expected 'int *', found char *"),
    ("int main() {\n    int a;\n    return *a;\n}\n", 3, "only a pointer can have a * in front, this is 'int'"),
    ("int main() {\n    void *p = 0;\n    return *p;\n}\n", 3, "a void has no size"),
    ("int main() {\n    void *p = 0;\n    p++;\n}\n", 3, "a void has no size"),
    ("int main() {\n    return &5;\n}\n", 2, "this has no address"),
    ("int a[3];\nint main() {\n    a = 0;\n}\n", 3, "only a variable can be on the left of '='"),
    ("int a[3];\nint main() {\n    a++;\n}\n", 3, "only a variable can be changed by '++'"),
    ("int main() {\n    int a;\n    return a[1];\n}\n", 3, "only an array or a pointer can have a '['"),
    ("int a[3];\nint main() {\n    return a * 2;\n}\n", 3, "this needs numbers, not pointers"),
    ("int a[3];\nint main() {\n    return -a;\n}\n", 3, "this needs numbers, not pointers: '-'"),
    ("int a[3];\nint main() {\n    a + a;\n}\n", 3, "two pointers cannot be added"),
    ("int a[3];\nchar b[3];\nint main() {\n    return a - b;\n}\n", 4, "cannot subtract: 'int *', found char *"),
    ("int a[3];\nint main() {\n    return a == 5;\n}\n", 3, "cannot compare 'int *', found int"),
    ("void f() { }\nint main() {\n    return f();\n}\n", 3, "expected 'int', found void"),
    ("void f() { }\nint main() {\n    return 1 + f();\n}\n", 3, "a void function gives no value"),
    ("void f() { }\nint main() {\n    if (f()) return 1;\n}\n", 3, "a void function gives no value"),
    ("void f() {\n    return 1;\n}\nint main() { return 0; }\n", 2, "a void function cannot return a value"),
    ("int f() {\n    return;\n}\nint main() { return 0; }\n", 2, "this function has to return a value"),
    ("int main() {\n    void a;\n}\n", 2, "a variable cannot be void: 'a'"),
    ("int f(void *p int n) { return n; }\nint main() { return 0; }\n", 1, "expected ',' or ')', found 'int'"),
    ("int f(void *p, ) { return 3; }\nint main() { return 0; }\n", 1, "expected a type, found ')'"),
    ("int f(void, int a) { return a; }\nint main() { return 0; }\n", 1, "expected a name, found ','"),
    ("int f(int n) {\n    int n = 3;\n    return n;\n}\nint main() { return 0; }\n", 2, "there is already a variable 'n' here"),
    ("int main() {\n    int a = 1;\n    return " + "a||a&&a|a^a&a==a<a<<a+a*(" * 95 + "a" + ")" * 95 + ";\n}\n", 3, "the expression is too deep"),
    ("int main() {\n    syscall(1, 1, \"abc\\\n\");\n}\n", 2, "the string never ends"),
    # 陣列與全域變數
    ("int a[3] = { 1, 2, 3, 4 };\nint main() { return 0; }\n", 1, "more values than the array has room for: 'a'"),
    ("char a[3] = \"abcd\";\nint main() { return 0; }\n", 1, "more values than the array has room for: 'a'"),
    ("int a[];\nint main() { return 0; }\n", 1, "how big is the array 'a'?"),
    ("int a[0];\nint main() { return 0; }\n", 1, "a strange size for the array 'a'"),
    ("int n;\nint a[n];\nint main() { return 0; }\n", 2, "expected a constant, found 'n'"),
    ("int a = 1 / 0;\nint main() { return 0; }\n", 1, "a constant divided by zero"),
    ("int main() {\n    int a[3] = { 1, 2, 3 };\n}\n", 2, "only a global array can start with values: 'a'"),
    ("int main() {\n    char a[60000];\n}\n", 2, "too big for the stack, make it global"),
    ("int main() {\n    int a[9000];\n    int b[9000];\n}\n", 3, "do not fit on the stack (64 KB); make 'b' global"),
    ("int a[400000];\nint main() { return 0; }\n", 1, "does not fit"),
    ("int a;\nint a;\nint main() { return 0; }\n", 2, "there are two things called 'a'"),
    ("int a;\nint a() { return 1; }\nint main() { return 0; }\n", 2, "there is already a variable 'a'"),
    ("char *s = 5;\nint main() { return 0; }\n", 1, "a global pointer can only start with 0 or a string"),
    ("int *s = \"a\";\nint main() { return 0; }\n", 1, "expected 'int *', found char *"),
    # 迴圈、註解、字元、#define
    ("int main() {\n    break;\n}\n", 2, "only inside a loop: 'break'"),
    ("int main() {\n    while (1) { }\n    continue;\n}\n", 3, "only inside a loop: 'continue'"),
    ("int main() {\n    for (int i = 0; i < 3; i++) { }\n    return i;\n}\n", 3, "there is no variable 'i'"),
    ("int main() {\n    for (;;;) { }\n}\n", 2, "expected an expression, found ';'"),
    ("int main() {\n    /* a\n b */ x;\n}\n", 3, "there is no variable 'x'"),
    ("int main() {\n    /* a\n b\n}\n", 2, "the comment never ends"),
    ("int main() {\n    return 'ab';\n}\n", 2, "one character between two ' "),
    ("int main() {\n    return '';\n}\n", 2, "one character between two ' "),
    ("int main() {\n    return 'a;\n}\n", 2, "the character never ends"),
    ("#define N\nint main() { return 0; }\n", 1, "#define needs a number after 'N'"),
    ("#define N \"a\"\nint main() { return 0; }\n", 1, "expected a constant, found '\"a\"'"),
    ("#define N(a) 1\nint main() { return 0; }\n", 1, "can only give a name to a number: 'N'"),
    ("#define N 1\n#define N 2\nint main() { return 0; }\n", 2, "needs a new name, found 'N'"),
    ("#include <stdio.h>\nint main() { return 0; }\n", 1, "instead of #include, give cc all the files"),
    ("int main() {\n    return sizeof 3;\n}\n", 2, "sizeof needs a type or a variable, found '3'"),
    ("int main() {\n    return 0x;\n}\n", 2, "a strange number"),
    ("int a;\nint main() {\n    5++;\n}\n", 3, "expected ';', found '++'"),
]


def samples(d):
    """tests/cc 裡的程式：和先寫好的答案比。答案來自 gcc（tests/cc/expected.txt，QEMU 裡會再和 gcc 編的那一份比一次）"""
    want = {}
    for part in open("tests/cc/expected.txt", encoding="utf-8").read().split("=== ")[1:]:
        head, _, body = part.partition("\n")
        name, code = head.split()
        want[name] = (int(code), body)
    for name, answer in want.items():
        source = cc_gen.LIB + open(f"tests/cc/{name}.c", encoding="utf-8").read()
        code, err, elf = compile_(d, for_linux(source))
        assert code == 0, f"{name}.c：{err}"
        check_elf(elf)
        got = execute(d, elf)
        assert got == answer, f"{name}.c：\n  應該 {answer!r}\n  是   {got!r}"
        assert compile_(d, for_linux(source))[2] == elf, f"{name}.c：編兩次不一樣"
    return len(want)


def wrong(d):
    for source, line, message in WRONG:
        code, err, _ = compile_(d, source)
        want = f"t.c:{line}: " if line else "t.c: "
        assert code == 1 and err.startswith(want) and message in err and err.count("\n") == 1, f"寫錯的程式 {source[:70]!r}：\n  應該 {want}…{message}\n  是   {err!r}"
    return len(WRONG)


# 小程式與它的結束碼：亂數程式不會寫的寫法
RIGHT = [
    ("int f() { }\nint main() {\n    7;\n    return f();\n}\n", 0),                          # 走到最後都沒有 return：回 0
    ("int main() { return \"a\" \"b\" == \"ab\"; }\n", 0),                                 # 兩個字串，兩個地方
    ('int main() { return "\\033[2J" == 0; }\n', 0),
    ("int f(void *p[], int n) { return p[n] == 0; }\nvoid *a[2];\nint main(void) { return f(a, 1); }\n", 1),
    ("int f(int);\n", None),                                                             # 參數要有名字
]


def special(d):
    for source, want in RIGHT:
        code, err, elf = compile_(d, source)
        assert (code == 0) == (want is not None), f"{source!r}：{err}"
        assert "\\033" not in source or b"\x1b[2J\0" in elf, "\\033 是一個字，不是三個"
        assert want is None or execute(d, elf)[0] == want, f"{source!r}：結束碼 {execute(d, elf)[0]}，應該 {want}"
    source = "int main() {\n" + "    syscall(1, 1, \"hello\", 5);\n" * 300 + "}\n"
    size = len(compile_(d, source)[2])
    assert size > 8192, size
    for left in (0, 50, 4096, size - 1):                      # 硬碟在一半滿了：要說，寫了一半的產物不能留著（compile_ 會看）
        code, err, _ = compile_(d, source, CC_DISK=str(left))
        assert code == 1 and err == "t.elf: the disk is full\n", f"硬碟剩 {left}：{err!r}"
    assert compile_(d, source, CC_DISK=str(size))[0] == 0
    for name in ("t.txt", "./t.txt"):           # 產物就是原始檔：不能把它蓋掉
        with open(f"{d}/t.txt", "w") as f:
            f.write("int main() { }\n")
        r = subprocess.run([CC, "t.txt", name], cwd=d, capture_output=True, text=True, env=ENV)
        assert r.returncode == 1 and "it is one of the source files" in r.stderr and open(f"{d}/t.txt").read() == "int main() { }\n", r.stderr
    # 好幾個原始檔：前面的名字後面看得到；錯誤說的是那一個檔案、它自己的第幾行
    for a, b, want in (("int g;\n\n\nint f(int x) { return x + g; }\n", "int main() {\n    g = 2;\n    return f(3);\n}\n", 5),
                       ("int f() {\n\n\n    return 1;\n}\n", "int main() {\n    return f(1);\n}\n", "b.c:2: wrong number of arguments for 'f'\n"),
                       ("int f();\n\nint h() { return f(); }\n", "\nint main() { return h(); }\n", "a.c:3: it is declared, but nobody wrote it: 'f'\n"),
                       ("int f() {\n\n", "}\nint main() { return 0; }\n", "a.c:1: expected '}', found the end of the file\n")):
        for name, s in (("a.c", a), ("b.c", b)):
            with open(f"{d}/{name}", "w") as f:
                f.write(s)
        r = subprocess.run([CC, "a.c", "b.c", "ab.elf"], cwd=d, capture_output=True, text=True, env=ENV)
        assert r.stderr == (want if isinstance(want, str) else ""), r.stderr
        assert isinstance(want, str) or execute(d, open(f"{d}/ab.elf", "rb").read())[0] == want
    with open(f"{d}/t.elf", "w") as f:                        # 上一次的產物還在，這次編不出來：不能留著舊的
        f.write("old")
    with open(f"{d}/t.c", "w") as f:
        f.write("int main() {\n")
    subprocess.run([CC, "t.c", "t.elf"], cwd=d, capture_output=True, env=ENV)
    assert not os.path.exists(f"{d}/t.elf"), "編不出來，上一次的產物還在"
    for source in ("int main() {\n" + "    syscall(1, 1, 1, 1);\n" * 50000 + "}\n", "int main() {\n    syscall(1, 1, \"" + "x" * 1100000 + "\", 1);\n}\n"):
        code, err, _ = compile_(d, source)
        assert code == 1 and "the program is too big" in err, err


def one(seed, cc):
    global CC
    CC = cc
    rnd = random.Random(seed)
    try:
        with tempfile.TemporaryDirectory() as d:
            source, answer, answer_code = cc_gen.program(rnd)
            code, err, elf = compile_(d, for_linux(source))
            assert code == 0, f"{err}\n{source}"
            if seed % 20 == 0:
                check_elf(elf)
            got = execute(d, elf)
            assert got == (answer_code, answer), f"印出來的不一樣\n{source}\n  應該 {answer_code} {answer[-200:]!r}\n  是   {got[0]} {got[1][-200:]!r}"
            for _ in range(8):                                # 弄壞一個地方：不一定是錯的程式，可是編譯器不能當掉，也不能編出壞的檔案
                b = bytearray(source.encode())
                k = rnd.randrange(len(b))
                how = rnd.randrange(5)
                if how == 0: del b[k:]
                elif how == 1: del b[k:k + rnd.randrange(1, 30)]
                elif how == 2: b[k] = rnd.choice(b'(){};,"=+-!<&|\\9a\n\0\xff')
                elif how == 3: b[k:k] = rnd.choice([b"(", b"{", b"}", b'"', b"int ", b"return ", b"99999999999", b"x" * 3000])
                else: b = bytearray(rnd.randbytes(rnd.randrange(1, 300)))
                code, err, elf = compile_(d, bytes(b))
                if code == 0:
                    check_elf(elf)
                else:
                    assert re.match(r"t\.c(:\d+)?: .", err) and err.count("\n") == 1, f"訊息不對：{err!r}"
                    line = int(re.match(r"t\.c:?(\d*)", err)[1] or 1)
                    assert line <= b.count(b"\n") + 1, f"行號超過檔案：{err!r}"
    except (AssertionError, subprocess.TimeoutExpired) as e:
        return f"種子 {seed}：{e}"


def main():
    global CC
    CC = os.path.abspath(sys.argv[1])
    rounds, first = int(sys.argv[2]) if len(sys.argv) > 2 else 400, int(sys.argv[3]) if len(sys.argv) > 3 else 1
    with tempfile.TemporaryDirectory() as d:
        n_samples, n_wrong = samples(d), wrong(d)
        special(d)
    with ProcessPoolExecutor(os.cpu_count() or 2) as ex:      # 不能用執行緒：別條正在 fork 的話，剛寫好的執行檔還有人開著，跑不起來
        bad = []
        for b in ex.map(one, range(first, first + rounds), [CC] * rounds):
            if b:
                print("FAIL:", b, flush=True)
                bad.append(b)
            if len(bad) == 2:                                 # 夠了：停不下來的程式一個要等十秒，不用等完四百個
                ex.shutdown(wait=False, cancel_futures=True)
                break
    if bad:
        sys.exit("FAIL: 亂數程式有不對的")
    print(f"PASS: 編譯器：{n_samples} 個範例、{n_wrong} 個寫錯的程式、{rounds} 個亂數程式都對；弄壞的 {8 * rounds} 個也沒有讓它當掉")


if __name__ == "__main__":
    main()
