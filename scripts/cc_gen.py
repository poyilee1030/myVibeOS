"""cc_gen.py — 亂數產生 C 程式，答案由 Python 算（Step 58；Step 59 加上指標、陣列、char、for）。scripts/cc-test.py 與 scripts/cc-disk.py 用

  程式是一棵樹：show() 印成 C，run() 直接在 Python 裡照 C 的規矩算（32 位元、除法往 0 取整、&& 與 || 右邊可能不算、
  char 只留 8 個位元、指標不能走出陣列）。兩個運算元都有副作用的時候 C 沒有規定誰先，這裡照編譯器的做法：左邊先。
"""
LIB = open("tests/cc/lib.inc", encoding="utf-8").read()


def wrap(v, bits=32):
    half = 1 << (bits - 1)
    return (v + half) % (2 * half) - half


def divide(a, b):
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


OPS = {"|": (3, lambda a, b: a | b), "^": (4, lambda a, b: a ^ b), "&": (5, lambda a, b: a & b),
       "==": (6, lambda a, b: a == b), "!=": (6, lambda a, b: a != b),
       "<": (7, lambda a, b: a < b), ">": (7, lambda a, b: a > b), "<=": (7, lambda a, b: a <= b), ">=": (7, lambda a, b: a >= b),
       "<<": (8, lambda a, b: a << b), ">>": (8, lambda a, b: a >> b),
       "+": (9, lambda a, b: a + b), "-": (9, lambda a, b: a - b),
       "*": (10, lambda a, b: a * b), "/": (10, divide), "%": (10, lambda a, b: a - b * divide(a, b))}


class Bad(Exception):
    """除以 0、走出陣列、跑太久：C 沒有答案，整個程式重來"""


def compute(op, a, b):
    if op in "/%" and (b == 0 or (b == -1 and a == -2**31)) or op in ("<<", ">>") and not 0 <= b < 32:
        raise Bad
    return wrap(int(OPS[op][1](a, b)))


class Env:
    def __init__(self, functions, memory):
        self.functions, self.memory, self.out, self.steps = functions, memory, [], 0
        self.hidden = {}                                      # 這一對大括號宣告的名字，外層同名的那一個原本是多少

    def tick(self):
        self.steps += 1
        if self.steps > 20000:
            raise Bad


# 名字的第一個字就是型別：int 是 a-h、x-z、i、g（全域），char 是 k、m（全域），指標是 p（int *）、q（char *），陣列是 A（int）、S（char）
def is_char(name): return name[0] in "kmSq"


# ---- 式子：show(level) 印成 C，外面的優先順序是 level，需要時加括號；run(env, 變數)
#      12 是寫在 -、!、* 的後面，13 是後面還要接 [ ] 或 ++

def tight(s, level): return f"({s})" if level > 12 else s


class Num:
    def __init__(self, v, text=None): self.v, self.text = v, text or str(v)
    def show(self, level=0): return self.text
    def run(self, env, v): return self.v


class Un:
    def __init__(self, op, a): self.op, self.a = op, a
    def show(self, level=0): return tight(self.op + (" " if self.op == "-" else "") + self.a.show(12), level)
    def run(self, env, v):
        x = self.a.run(env, v)
        return wrap(-x) if self.op == "-" else ~x if self.op == "~" else wrap(x, 8) if self.op == "(char)" else int(x == 0)


class Bin:
    def __init__(self, op, a, b): self.op, self.a, self.b = op, a, b
    def show(self, level=0):
        mine = OPS[self.op][0]
        s = f"{self.a.show(mine)} {self.op} {self.b.show(mine + 1)}"
        return f"({s})" if mine < level else s
    def run(self, env, v):
        a = self.a.run(env, v)
        return compute(self.op, a, self.b.run(env, v))


class Logic:
    def __init__(self, op, a, b): self.op, self.a, self.b = op, a, b
    def show(self, level=0):
        mine = 2 if self.op == "&&" else 1
        s = f"{self.a.show(mine)} {self.op} {self.b.show(mine + 1)}"
        return f"({s})" if mine < level else s
    def run(self, env, v):
        a = self.a.run(env, v)
        if (a == 0) == (self.op == "&&"):
            return int(a != 0)
        return int(self.b.run(env, v) != 0)


class Call:
    def __init__(self, name, args): self.name, self.args = name, args
    def show(self, level=0): return f"{self.name}({', '.join(a.show() for a in self.args)})"
    def run(self, env, v):
        env.tick()
        params, body = env.functions[self.name]
        args = [a.run(env, v) for a in self.args]
        return body.run(env, {p: wrap(a, 8) if p[0] == "k" else a for p, a in zip(params, args)})


# ---- 放得進東西的地方：where() 先算好是哪裡，get、put 再去拿、去放。指標的值是（陣列的名字, 第幾個）

class Place:
    def run(self, env, v): return self.get(env, v, self.where(env, v))


class Var(Place):
    def __init__(self, name): self.name = name
    def show(self, level=0): return self.name
    def where(self, env, v): return None
    def get(self, env, v, at): return (v if self.name in v else env.memory)[self.name]
    def put(self, env, v, at, x):
        (v if self.name in v else env.memory)[self.name] = x = wrap(x, 8) if self.name[0] in "km" else x
        return x


class Cell(Place):
    """指標指到的那一格。how：*p、p[1]、A[e & 7]"""
    def __init__(self, base, offset=None, mask=None): self.base, self.offset, self.mask = base, offset, mask
    def show(self, level=0):
        if self.offset is None: return tight("*" + self.base.show(12), level)
        return f"{self.base.show(13)}[{self.offset.show(6)} & {self.mask}]" if self.mask is not None else f"{self.base.show(13)}[{self.offset.show()}]"
    def where(self, env, v):
        name, i = self.base.run(env, v)
        if self.offset is not None:
            k = self.offset.run(env, v)
            i += k & self.mask if self.mask is not None else k
        if not 0 <= i < len(env.memory[name]):
            raise Bad
        return name, i
    def get(self, env, v, at): return env.memory[at[0]][at[1]]
    def put(self, env, v, at, x):
        env.memory[at[0]][at[1]] = x = wrap(x, 8) if is_char(at[0]) else x
        return x


class Array:
    def __init__(self, name): self.name = name
    def show(self, level=0): return self.name
    def run(self, env, v): return self.name, 0


class Move:
    """指標加減一個數字"""
    def __init__(self, base, op, k): self.base, self.op, self.k = base, op, k
    def show(self, level=0):
        s = f"{self.k} + {self.base.show(10)}" if self.op == "r" else f"{self.base.show(9)} {self.op} {self.k}"
        return f"({s})" if level > 9 else s
    def run(self, env, v):
        name, i = self.base.run(env, v)
        i += -self.k if self.op == "-" else self.k
        if not 0 <= i <= len(env.memory[name]):
            raise Bad
        return name, i


class Address:
    def __init__(self, cell): self.cell = cell
    def show(self, level=0): return tight("&" + self.cell.show(12), level)
    def run(self, env, v): return self.cell.where(env, v)


class Distance:
    """同一個陣列裡的兩個指標：相減或比較"""
    def __init__(self, op, a, b): self.op, self.a, self.b = op, a, b
    def show(self, level=0):
        mine = OPS[self.op][0]
        s = f"{self.a.show(mine)} {self.op} {self.b.show(mine + 1)}"
        return f"({s})" if mine < level else s
    def run(self, env, v):
        (m, i), (n, j) = self.a.run(env, v), self.b.run(env, v)
        if m != n:
            raise Bad
        return compute(self.op, i, j)


class Set:
    """a = e、a += e。指標也可以：p = A + 1、p += 2"""
    def __init__(self, place, op, a): self.place, self.op, self.a = place, op, a
    def show(self, level=0):
        s = f"{self.place.show(12)} {self.op}= {self.a.show()}"
        return f"({s})" if level else s
    def run(self, env, v):
        at = self.place.where(env, v)
        if not self.op:
            return self.place.put(env, v, at, self.a.run(env, v))
        old = self.place.get(env, v, at)
        x = self.a.run(env, v)
        return self.place.put(env, v, at, moved(env, old, x if self.op == "+" else -x) if isinstance(old, tuple) else compute(self.op, old, x))


def moved(env, pointer, k):
    if not 0 <= pointer[1] + k <= len(env.memory[pointer[0]]):
        raise Bad
    return pointer[0], pointer[1] + k


class Bump:
    def __init__(self, place, op, before): self.place, self.op, self.before = place, op, before
    def show(self, level=0): return tight(self.op + self.place.show(12), level) if self.before else self.place.show(13) + self.op
    def run(self, env, v):
        at = self.place.where(env, v)
        old, k = self.place.get(env, v, at), 1 if self.op == "++" else -1
        new = self.place.put(env, v, at, moved(env, old, k) if isinstance(old, tuple) else wrap(old + k))
        return new if self.before else old


# ---- 亂數：scope 是現在看得到的名字

class Scope:
    def __init__(self, names, arrays, calls): self.names, self.arrays, self.calls = names, arrays, calls
    def inner(self): return Scope(list(self.names), self.arrays, self.calls)
    def numbers(self): return [n for n in self.names if n[0] not in "pq"]
    def pointers(self): return [n for n in self.names if n[0] in "pq"]


def pointer(rnd, s, char):
    """一個 int * 或 char * 的式子"""
    some = [n for n in s.pointers() if is_char(n) == char]
    base = Var(rnd.choice(some)) if some and rnd.random() < 0.6 else Array(rnd.choice([a for a in s.arrays if is_char(a) == char]))
    k = rnd.random()
    return base if k < 0.4 else Move(base, rnd.choice("+-r"), rnd.randrange(4)) if k < 0.8 else Address(Cell(base, Num(rnd.randrange(4))))


def place(rnd, s, deep):
    k = rnd.random()
    if k < 0.5 and s.numbers(): return Var(rnd.choice(s.numbers()))
    if k < 0.8: return Cell(Array(rnd.choice(s.arrays)), expression(rnd, s, min(deep, 1)), 7)
    return Cell(pointer(rnd, s, rnd.random() < 0.5), None if rnd.random() < 0.5 else Num(rnd.randrange(3)))


def expression(rnd, s, deep):
    k = rnd.random()
    if deep == 0 or k < 0.15:
        if rnd.random() < 0.6: return place(rnd, s, 0) if deep else (Var(rnd.choice(s.numbers())) if s.numbers() else Num(4))
        return rnd.choice([Num(rnd.choice([0, 1, 2, 3, 7, 10, 100, 255, 65536, 2147483647, rnd.randrange(1000)])), Num(ord("a"), "'a'"), Num(10, "'\\n'"), Num(0x1F0, "0x1F0"), Num(6, "SIX")])
    sub = lambda: expression(rnd, s, deep - 1)
    if k < 0.24: return Un(rnd.choice(["-", "!", "~", "(char)"]), sub())
    if k < 0.34: return Logic(rnd.choice(["&&", "||"]), sub(), sub())
    if k < 0.40: return Set(place(rnd, s, deep - 1), rnd.choice(["", "", "+", "-", "*", "&", "|", "^"]), sub())
    if k < 0.45: return Bump(place(rnd, s, deep - 1), rnd.choice(["++", "--"]), rnd.random() < 0.5)
    if k < 0.53 and s.calls:
        name, params = rnd.choice(s.calls)
        return Call(name, [pointer(rnd, s, is_char(p)) if p[0] in "pq" else sub() for p in params])
    if k < 0.57:
        char = rnd.random() < 0.5
        return Distance(rnd.choice(["-", "<", ">=", "==", "!="]), pointer(rnd, s, char), pointer(rnd, s, char))
    if k < 0.62: return Bin(rnd.choice(["<<", ">>"]), sub(), Num(rnd.randrange(32)))
    return Bin(rnd.choice([o for o in OPS if o not in ("<<", ">>")]), sub(), sub())


# ---- 句子：show(縮排) 是好幾行；run 回 None、BREAK、CONTINUE，或 (return 的值,)

BREAK, CONTINUE = "break", "continue"


class Block:
    def __init__(self, items, names=()): self.items, self.names = items, names
    def show(self, pad):
        return "{\n" + "".join(f"{pad}    {s.show(pad + '    ')}\n" for s in self.items) + pad + "}"
    def run(self, env, v):
        r, outer, env.hidden = None, env.hidden, {}
        for s in self.items:
            r = s.run(env, v)
            if r is not None:
                break
        for n, old in env.hidden.items():                     # 出了大括號，裡面宣告過的就沒有了；break 走掉、還沒有宣告到的不算
            if old is None:
                del v[n]
            else:
                v[n] = old
        env.hidden = outer
        return r


class Body(Block):
    """函式：run 回傳 return 的值"""
    def run(self, env, v): return super().run(env, v)[0]


class Declare:
    def __init__(self, name, a): self.name, self.a = name, a
    def show(self, pad): return f"{'char' if is_char(self.name) else 'int'} {'*' if self.name[0] in 'pq' else ''}{self.name} = {self.a.show()};"
    def run(self, env, v):
        x = self.a.run(env, v)
        env.hidden[self.name] = v.get(self.name)              # 藏起來的是這一刻的值：大括號裡、宣告之前還可以改到外層的
        v[self.name] = wrap(x, 8) if self.name[0] == "k" else x


class Do:
    def __init__(self, a): self.a = a
    def show(self, pad): return self.a.show() + ";"
    def run(self, env, v): self.a.run(env, v)


class Print:
    def __init__(self, a): self.a = a
    def show(self, pad): return f"putn({self.a.show()});\n{pad}newline();"
    def run(self, env, v): env.out.append(str(self.a.run(env, v)))


class If:
    def __init__(self, c, a, b): self.c, self.a, self.b = c, a, b
    def show(self, pad): return f"if ({self.c.show()}) {self.a.show(pad)}" + (f" else {self.b.show(pad)}" if self.b else "")
    def run(self, env, v):
        if self.c.run(env, v): return self.a.run(env, v)
        return self.b.run(env, v) if self.b else None


class Jump:
    """迴圈裡的 if (…) break;"""
    def __init__(self, c, what): self.c, self.what = c, what
    def show(self, pad): return f"if ({self.c.show()}) {self.what};"
    def run(self, env, v): return self.what if self.c.run(env, v) else None


class Loop:
    """一定會停：自己有一個計數的變數 i。一半寫成 while，一半寫成 for"""
    def __init__(self, i, n, c, body, is_for): self.i, self.n, self.c, self.body, self.is_for = i, n, c, body, is_for
    def show(self, pad):
        if self.is_for:
            return f"for (int {self.i} = 0; {self.i} < {self.n} && {self.c.show(3)}; {self.i}++) {self.body.show(pad)}"
        return f"while ({self.i}++ < {self.n} && {self.c.show(3)}) {self.body.show(pad)}"
    def run(self, env, v):
        r = None
        if self.is_for:
            v[self.i] = 0
        while True:
            go = v[self.i] < self.n
            if not self.is_for:
                v[self.i] += 1
            if not go or not self.c.run(env, v):
                break
            env.tick()
            r = self.body.run(env, v)
            if r == BREAK or isinstance(r, tuple):
                break
            if self.is_for:
                v[self.i] += 1
        if self.is_for:
            v.pop(self.i, None)
        return r if isinstance(r, tuple) else None


class Return:
    def __init__(self, a): self.a = a
    def show(self, pad): return f"return {self.a.show()};"
    def run(self, env, v): return (self.a.run(env, v),)


def block(rnd, s, deep, count, looping=False, kind=Block):
    s, mine, items = s.inner(), [], []
    for _ in range(rnd.randrange(1, 5)):
        k = rnd.random()
        if k < 0.25 and len(s.names) < 14:
            n = rnd.choice([c for c in ["a", "b", "c", "d", "e", "k1", "k2", "k3", "p1", "p2", "q1", "q2"] if c not in mine])      # 可以和外面的同名
            hidden = Scope([x for x in s.names if x != n], s.arrays, s.calls)               # int a = a; 讀到的是自己：不產生這種
            items.append(Declare(n, pointer(rnd, hidden, is_char(n)) if n[0] in "pq" else expression(rnd, hidden, 2)))
            mine.append(n)
            if n not in s.names:
                s.names.append(n)
        elif k < 0.42: items.append(Print(expression(rnd, s, 3)))
        elif k < 0.50 and s.pointers():
            p = rnd.choice(s.pointers())
            items.append(Do(rnd.choice([Set(Var(p), "", pointer(rnd, s, is_char(p))), Set(Var(p), rnd.choice("+-"), Num(rnd.randrange(3))), Bump(Var(p), rnd.choice(["++", "--"]), rnd.random() < 0.5)])))
        elif k < 0.70 or deep == 0: items.append(Do(Set(place(rnd, s, 2), rnd.choice(["", "", "+", "-", "|"]), expression(rnd, s, 3))))
        elif k < 0.80: items.append(If(expression(rnd, s, 2), block(rnd, s, deep - 1, count, looping), block(rnd, s, deep - 1, count, looping) if rnd.random() < 0.5 else None))
        elif k < 0.85 and looping: items.append(Jump(expression(rnd, s, 1), rnd.choice([BREAK, CONTINUE])))
        elif k < 0.96:
            count[0] += 1
            i, is_for = f"i{count[0]}", rnd.random() < 0.5
            if not is_for:
                items.append(Declare(i, Num(0)))
                mine.append(i)
            items.append(Loop(i, rnd.randrange(1, 7), expression(rnd, s, 1), block(rnd, s, deep - 1, count, True), is_for))
        elif rnd.random() < 0.3: items.append(Return(expression(rnd, s, 2)))
    return kind(items, mine)


def program(rnd, big=1):
    """回傳（原始碼, 它會印出什麼, 結束碼）"""
    while True:
        memory, top = {}, ["#define SIX 6\n"]
        for name in ("g1", "g2", "m1", "m2"):
            memory[name] = x = rnd.choice([0, 5, -3, 100])
            top.append(f"{'char' if is_char(name) else 'int'} {name}{f' = {x}' if x else ''};\n")
        for name in ("A1", "A2", "S1", "S2"):
            n = rnd.choice([8, 9, 13])
            values = [rnd.randrange(-100, 100) for _ in range(rnd.choice([0, 3, n]))]
            memory[name] = values + [0] * (n - len(values))
            top.append(f"{'char' if is_char(name) else 'int'} {name}[{n}]" + (f" = {{ {', '.join(map(str, values))} }}" if values else "") + ";\n")
        functions, calls, count = {}, [], [0]
        outer = Scope(["g1", "g2", "m1", "m2"], ["A1", "A2", "S1", "S2"], calls)
        for i in range(rnd.randrange(0, 4) * big):
            params = [rnd.choice(["x", "k", "p", "q"]) + str(j) for j in range(5, 5 + rnd.randrange(0, 5))]
            s = Scope(outer.names + params, outer.arrays, list(calls))
            body = block(rnd, s, rnd.randrange(0, 2), count, kind=Body)
            body.items.append(Return(expression(rnd, s, 3)))
            functions[f"f{i}"] = (params, body)
            spell = ", ".join(f"{'char' if is_char(p) else 'int'} {'*' if p[0] in 'pq' else ''}{p}" for p in params)
            top.append(f"\nint f{i}({spell}) {body.show('')}\n")
            calls.append((f"f{i}", params))
        main = Body([Print(expression(rnd, outer, rnd.randrange(2, 6))) for _ in range(8)] + [block(rnd, outer, 3, count) for _ in range(4 * big)])
        main.items.append(Return(Num(0)))
        env = Env(functions, memory)
        try:
            code = main.run(env, {})
        except (Bad, RecursionError):
            continue
        for name, x in memory.items():                        # 最後把每一格都印出來：寫錯地方的話，這裡看得到
            env.out.append(" ".join(map(str, x)) + " " if isinstance(x, list) else str(x))
        if rnd.random() < 0.5:                                # 先宣告、後面才寫：呼叫的時候還不知道它在哪裡
            later = [t for t in top if t.startswith("\nint f")]
            top = [t for t in top if t not in later] + [t[1:t.index(")") + 1] + ";\n" for t in later]
        else:
            later = []
        last = "".join(f"    for (int i = 0; i < {len(x)}; i++) {{\n        putn({name}[i]);\n        space();\n    }}\n    newline();\n" if isinstance(x, list) else
                       f"    putn({name});\n    newline();\n" for name, x in memory.items())
        return LIB + "".join(top) + f"\nint work() {main.show('')}\n\nint main() {{\n    int result = work();\n{last}    return result;\n}}\n" + "".join(later), "".join(s + "\n" for s in env.out), code & 255
