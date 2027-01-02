"""cc_gen.py — 亂數產生 C 程式，答案由 Python 算（Step 58）。scripts/cc-test.py 與 scripts/cc-disk.py 用

  程式是一棵樹：show() 印成 C，run() 直接在 Python 裡照 C 的規矩算（32 位元、除法往 0 取整、&& 與 || 右邊可能不算）。
  兩個運算元都有副作用的時候 C 沒有規定誰先，這裡照編譯器的做法：左邊先。
"""
LIB = open("tests/cc/lib.inc", encoding="utf-8").read()


def wrap(v):
    return (v + 2**31) % 2**32 - 2**31


def divide(a, b):
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


OPS = {"+": (5, lambda a, b: a + b), "-": (5, lambda a, b: a - b), "*": (6, lambda a, b: a * b),
       "/": (6, divide), "%": (6, lambda a, b: a - b * divide(a, b)),
       "<": (4, lambda a, b: a < b), ">": (4, lambda a, b: a > b), "<=": (4, lambda a, b: a <= b), ">=": (4, lambda a, b: a >= b),
       "==": (3, lambda a, b: a == b), "!=": (3, lambda a, b: a != b)}


class Bad(Exception):
    """除以 0、溢位的除法、跑太久：C 沒有答案，整個式子重來"""


class Env:
    def __init__(self, functions):
        self.functions, self.out, self.steps = functions, [], 0
        self.hidden = {}                                      # 這一對大括號宣告的名字，外層同名的那一個原本是多少

    def tick(self):
        self.steps += 1
        if self.steps > 20000:
            raise Bad


# 每個節點：show(level) 印成 C，外面的優先順序是 level，需要時加括號；run(env, 變數)

class Num:
    def __init__(self, v): self.v = v
    def show(self, level=0): return str(self.v)
    def run(self, env, v): return self.v


class Var:
    def __init__(self, name): self.name = name
    def show(self, level=0): return self.name
    def run(self, env, v): return v[self.name]


class Un:
    def __init__(self, op, a): self.op, self.a = op, a
    def show(self, level=0): return self.op + (" " if self.op == "-" else "") + self.a.show(9)
    def run(self, env, v):
        x = self.a.run(env, v)
        return wrap(-x) if self.op == "-" else int(x == 0)


class Bin:
    def __init__(self, op, a, b): self.op, self.a, self.b = op, a, b
    def show(self, level=0):
        mine = OPS[self.op][0]
        s = f"{self.a.show(mine)} {self.op} {self.b.show(mine + 1)}"
        return f"({s})" if mine < level else s
    def run(self, env, v):
        a = self.a.run(env, v)
        b = self.b.run(env, v)
        if self.op in "/%" and (b == 0 or (b == -1 and a == -2**31)):
            raise Bad
        return wrap(int(OPS[self.op][1](a, b)))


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


class Set:
    def __init__(self, name, a): self.name, self.a = name, a
    def show(self, level=0): return f"({self.name} = {self.a.show()})" if level else f"{self.name} = {self.a.show()}"
    def run(self, env, v):
        v[self.name] = x = self.a.run(env, v)
        return x


class Call:
    def __init__(self, name, args): self.name, self.args = name, args
    def show(self, level=0): return f"{self.name}({', '.join(a.show() for a in self.args)})"
    def run(self, env, v):
        env.tick()
        params, body = env.functions[self.name]
        return body.run(env, dict(zip(params, [a.run(env, v) for a in self.args])))


def expression(rnd, names, calls, deep):
    k = rnd.random()
    if deep == 0 or k < 0.15:
        return Var(rnd.choice(names)) if names and rnd.random() < 0.5 else Num(rnd.choice([0, 1, 2, 3, 7, 10, 100, 255, 65536, 2147483647, rnd.randrange(1000)]))
    sub = lambda: expression(rnd, names, calls, deep - 1)
    if k < 0.25: return Un(rnd.choice("-!"), sub())
    if k < 0.37: return Logic(rnd.choice(["&&", "||"]), sub(), sub())
    if k < 0.42 and names: return Set(rnd.choice(names), sub())
    if k < 0.50 and calls:
        name, n = rnd.choice(calls)
        return Call(name, [sub() for _ in range(n)])
    return Bin(rnd.choice(list(OPS)), sub(), sub())


# 句子：show(縮排) 是好幾行；run 回 None，或 return 的值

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
        for n in self.names:                                  # 出了大括號，裡面宣告的就沒有了
            v.pop(n, None)
        v.update(env.hidden)
        env.hidden = outer
        return r


class Declare:
    def __init__(self, name, a): self.name, self.a = name, a
    def show(self, pad): return f"int {self.name} = {self.a.show()};"
    def run(self, env, v):
        x = self.a.run(env, v)
        if self.name in v:                                    # 藏起來的是這一刻的值：大括號裡、宣告之前還可以改到外層的
            env.hidden[self.name] = v[self.name]
        v[self.name] = x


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


class While:
    """一定會停：自己有一個計數的變數"""
    def __init__(self, counter, n, c, body): self.counter, self.n, self.c, self.body = counter, n, c, body
    def show(self, pad):
        return f"while ({self.counter} < {self.n} && {self.c.show(3)}) {{\n{pad}    {self.counter} = {self.counter} + 1;\n{pad}    {self.body.show(pad + '    ')}\n{pad}}}"
    def run(self, env, v):
        while v[self.counter] < self.n and self.c.run(env, v):
            env.tick()
            v[self.counter] += 1
            r = self.body.run(env, v)
            if r is not None: return r


class Return:
    def __init__(self, a): self.a = a
    def show(self, pad): return f"return {self.a.show()};"
    def run(self, env, v): return self.a.run(env, v)


def block(rnd, names, calls, deep, count):
    names, mine, items = list(names), [], []
    for _ in range(rnd.randrange(1, 5)):
        k = rnd.random()
        if k < 0.25 and len(names) < 9:
            n = rnd.choice([c for c in "abcdefgh" if c not in mine])      # 可以和外面的同名
            a = expression(rnd, [x for x in names if x != n], calls, 2)   # int a = a; 讀到的是自己：不產生這種
            items.append(Declare(n, a))
            mine.append(n)
            if n not in names:
                names.append(n)
        elif k < 0.45: items.append(Print(expression(rnd, names, calls, 3)))
        elif k < 0.70 or deep == 0: items.append(Do(Set(rnd.choice(names), expression(rnd, names, calls, 3))) if names else Print(expression(rnd, names, calls, 2)))
        elif k < 0.85: items.append(If(expression(rnd, names, calls, 2), block(rnd, names, calls, deep - 1, count), block(rnd, names, calls, deep - 1, count) if rnd.random() < 0.5 else None))
        elif k < 0.95:
            count[0] += 1
            c = f"i{count[0]}"
            items.append(Declare(c, Num(0)))
            mine.append(c)
            items.append(While(c, rnd.randrange(1, 6), expression(rnd, names, calls, 1), block(rnd, names, calls, deep - 1, count)))
        elif rnd.random() < 0.3: items.append(Return(expression(rnd, names, calls, 2)))
    return Block(items, mine)


def program(rnd):
    """回傳（原始碼, 它會印出什麼, 結束碼）"""
    while True:
        functions, calls, parts, count = {}, [], [], [0]
        for i in range(rnd.randrange(0, 4)):
            params = list("xyzw")[:rnd.randrange(0, 5)]
            body = block(rnd, params, list(calls), rnd.randrange(0, 2), count)
            body.items.append(Return(expression(rnd, params, list(calls), 3)))
            functions[f"f{i}"] = (params, body)
            parts.append(f"int f{i}({', '.join('int ' + p for p in params)}) {body.show('')}\n")
            calls.append((f"f{i}", len(params)))
        main = Block([Print(expression(rnd, [], calls, rnd.randrange(2, 6))) for _ in range(10)] + [block(rnd, [], calls, 3, count) for _ in range(3)])
        main.items.append(Return(Num(0)))
        env = Env(functions)
        try:
            code = main.run(env, {})
        except Bad:
            continue
        if rnd.random() < 0.5:                                # 先宣告、後面才寫：呼叫的時候還不知道它在哪裡
            parts = [p[:p.index(")") + 1] + ";\n" for p in parts] + [f"\nint main() {main.show('')}\n"] + parts
            return LIB + "".join(parts), "".join(s + "\n" for s in env.out), code & 255
        return LIB + "\n".join(parts) + f"\nint main() {main.show('')}\n", "".join(s + "\n" for s in env.out), code & 255
