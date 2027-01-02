"""ansi.py — 在主機上假裝是 80×25 的終端機（Step 57）：規則和 kernel/vga.c、kernel/ansi.h 一樣，另外寫一次

  Screen().feed(文字) 之後：rows[列][行] 是字，reverse[列][行] 是不是反白，x、y 是游標。
"""
import re


class Screen:
    W, H = 80, 25

    def __init__(self):
        self.x = self.y = 0
        self.on = False                                  # 現在印的字要不要反白
        self.part = ""                                   # 收到一半的控制碼
        self.clear()

    def clear(self):
        self.rows = [[" "] * self.W for _ in range(self.H)]
        self.reverse = [[self.on] * self.W for _ in range(self.H)]

    def feed(self, text):
        for c in text:
            self.part = self.command(self.part + c) if self.part or c == "\033" else self.plain(c)
        return self

    def command(self, s):
        """s 是 ESC 開頭的一串。還沒完就回傳它，做完了回傳空字串"""
        if s[-1] == "\033":
            return "\033"
        if s[-1] < " ":
            return self.plain(s[-1])
        if len(s) == 2:
            return s if s[1] == "[" else ""
        if s[-1] < "@":
            return s
        if s[-1] in "HKJm":
            what, numbers = s[-1], [int(n or 0) for n in re.sub(r"[^\d;]", "", s).split(";")]
            a, b = (numbers + [0])[:2]
            if what == "H":
                self.y, self.x = min(max(a, 1), self.H) - 1, min(max(b, 1), self.W) - 1
            elif what == "K" and a == 0:
                self.rows[self.y][self.x:] = [" "] * (self.W - self.x)
                self.reverse[self.y][self.x:] = [self.on] * (self.W - self.x)
            elif what == "J" and a == 2:
                self.clear()
            elif what == "m":
                last = numbers[-1]
                self.on = True if last == 7 else False if last == 0 else self.on
        return ""

    def plain(self, c):
        if c == "\n": self.x, self.y = 0, self.y + 1
        elif c == "\r": self.x = 0
        elif c == "\b": self.x = max(self.x - 1, 0)
        elif c == "\t": self.x = (self.x + 8) & ~7
        elif c == "\f":
            self.clear()
            self.x = self.y = 0
        else:
            self.rows[self.y][self.x] = c
            self.reverse[self.y][self.x] = self.on
            self.x += 1
        if self.x >= self.W: self.x, self.y = 0, self.y + 1
        if self.y >= self.H:
            self.rows = self.rows[1:] + [[" "] * self.W]
            self.reverse = self.reverse[1:] + [[self.on] * self.W]
            self.y = self.H - 1
        return ""
