#!/usr/bin/env python3
"""從原稿產生 docs/*.html。章是產物，不手改；要改就改 src/ 的原稿再重建。

用法：
  python3 docs/_build/build.py            # 全部重建
  python3 docs/_build/build.py step01     # 只建一章（index 也會一起重建）

原稿 src/<章>.body.html 分四段，用標記隔開：

  <!--LEDE-->   章首導言（HTML）
  <!--BRIEF-->  導讀卡的三組 <dt>/<dd>：一句話、誰和誰互動、這一章不講
  <!--FILES-->  檔案表：每行「路徑 | 做什麼 | 小節 id（可省）」。小節預設是第一次節錄它的那一節；
                只在指令塊裡用到的檔案（教材範例）寫明小節 id；都沒有就是「—」。依小節順序排
  <!--BODY-->   正文。<h2 id="..."> 自動編節號

正文裡的指令（各佔一行）：

  @@L path=boot/boot.S lines=40-60,70-75 hot=42,45 cap="這段在做什麼" [rev=...]@@
      程式節錄：逐字取自 `git show <rev>:<path>`（rev 預設是這一章釘的 commit；
      rev=WT 表示 repo 工作目錄裡的檔案，只給 docs/examples/ 的教材範例用）。
      多段範圍之間自動放一行「…」。hot 的行號必須落在範圍內。
  @@C run=step01/boot [tag="..."]@@
      指令塊：runs/step01/boot.sh 裡 '# ---' 之後的那幾行，原樣放上來。
  @@O run=step01/boot [lines=8-12,20-22] [marks=9,11] [tag="..."] [note="..."]@@
      輸出塊：runs/step01/boot.txt 的指定行；marks 是要在行尾放 ①②… 的行號（依行號排序編號）。
      只取部分行時，自動在下方註明省略了什麼（note 可以蓋掉這段說明）。

行內參照：
  @@S:id@@ / @@S:step03#gdt@@   連到小節，文字是節號（別章會加上章名）
  @@FIG:id@@                    寫在 <figcaption> 裡，定義圖號（id 要和 <figure id> 相同）
  @@SCR:id@@                    同上，給 QEMU 截下的畫面（<figure class="screen">），編號「畫面 N.M」
  @@DATA:figs/x.png@@           圖檔內嵌成 data URI（QEMU 截圖由 tools/vgashot.py 產生）
  @@F:id@@ / @@F:step03#id@@    連到圖或畫面，文字是「圖 N.M」／「畫面 N.M」
"""
import html
import json
import re
import shlex
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from book import BUILD, CHAPTERS, BY_KEY, DOCS, REPO, RUNS, SRC, prev_next  # noqa: E402

MARKS = "①②③④⑤⑥⑦⑧⑨⑩⑪⑫⑬⑭⑮⑯⑰⑱⑲⑳"
TEMPLATE = (BUILD / "template.html").read_text(encoding="utf-8")


class BuildError(Exception):
    pass


# ---------------------------------------------------------------- 取原始碼
_cache = {}


def source_lines(path, rev):
    key = (path, rev)
    if key not in _cache:
        if rev == "WT":
            text = (REPO / path).read_text(encoding="utf-8")
        else:
            p = subprocess.run(["git", "-C", str(REPO), "show", f"{rev}:{path}"],
                               capture_output=True, text=True)
            if p.returncode != 0:
                raise BuildError(f"git show {rev}:{path} 失敗：{p.stderr.strip()}")
            text = p.stdout
        _cache[key] = text.split("\n")
        if _cache[key] and _cache[key][-1] == "":
            _cache[key].pop()
    return _cache[key]


def file_status(path, rev, prev_rev):
    """new / mod / same：和前一章的 commit 比。"""
    if rev == "WT":
        return "new"
    if prev_rev is None:          # 預備章引用 repo 的短節錄：不標新增或修改
        return "same"
    exists_prev = subprocess.run(["git", "-C", str(REPO), "cat-file", "-e", f"{prev_rev}:{path}"],
                                 capture_output=True).returncode == 0
    if not exists_prev:
        return "new"
    same = subprocess.run(["git", "-C", str(REPO), "diff", "--quiet", prev_rev, rev, "--", path],
                          capture_output=True).returncode == 0
    return "same" if same else "mod"


# ---------------------------------------------------------------- 語法上色
C_KW = set("""auto break case char const continue default do double else enum extern float for goto if
inline int long register return short signed sizeof static struct switch typedef union unsigned void
volatile while __asm__ __attribute__ size_t uint8_t uint16_t uint32_t uint64_t""".split())
LD_KW = set("ENTRY SECTIONS OUTPUT_FORMAT OUTPUT_ARCH PROVIDE ALIGN KEEP /DISCARD/".split())
SH_KW = set("if then else elif fi for do done while case esac in function return exit set export local cd".split())


def lang_of(path):
    name = Path(path).name
    if name == "Makefile":
        return "make"
    return {".S": "asm", ".s": "asm", ".c": "c", ".h": "c", ".ld": "ld", ".sh": "sh",
            ".py": "sh", ".asm": "nasm"}.get(Path(path).suffix, "plain")


def span(cls, s):
    return f'<span class="{cls}">{html.escape(s, quote=False)}</span>' if s else ""


def paint_line(line, lang, in_block):
    """回傳 (html, 行尾是否仍在 /* */ 註解裡)。"""
    out, i, n = [], 0, len(line)
    block_langs = ("asm", "c", "ld")
    while i < n:
        if in_block:
            j = line.find("*/", i)
            if j < 0:
                out.append(span("t-cmt", line[i:]))
                return "".join(out), True
            out.append(span("t-cmt", line[i:j + 2]))
            i, in_block = j + 2, False
            continue
        ch = line[i]
        if lang in block_langs and line.startswith("/*", i):
            in_block = True
            continue
        if lang == "c" and line.startswith("//", i):
            out.append(span("t-cmt", line[i:]))
            break
        if lang == "nasm" and ch == ";":
            out.append(span("t-cmt", line[i:]))
            break
        if lang in ("make", "sh") and ch == "#" and (i == 0 or line[i - 1] in " \t"):
            out.append(span("t-cmt", line[i:]))
            break
        if ch == '"' or (ch == "'" and lang in ("c", "sh")):
            j = i + 1
            while j < n and line[j] != ch:
                j += 2 if line[j] == "\\" else 1
            out.append(span("t-str", line[i:j + 1]))
            i = j + 1
            continue
        if lang == "asm" and ch == "%":
            m = re.match(r"%[a-z][a-z0-9]*", line[i:])
            if m:
                out.append(span("t-reg", m.group(0)))
                i += len(m.group(0))
                continue
        if lang == "asm" and ch == "$":
            m = re.match(r"\$[\w.()+\-]+", line[i:])
            if m:
                out.append(span("t-num", m.group(0)))
                i += len(m.group(0))
                continue
        if lang in ("asm", "c") and ch == "#" and line[:i].strip() == "":
            m = re.match(r"#\s*\w+", line[i:])
            if m:
                out.append(span("t-kw", m.group(0)))
                i += len(m.group(0))
                continue
        if lang == "asm" and ch == "." and (i == 0 or not (line[i - 1].isalnum() or line[i - 1] == "_")):
            m = re.match(r"\.[A-Za-z_][\w.]*", line[i:])
            if m:
                out.append(span("t-kw", m.group(0)))
                i += len(m.group(0))
                continue
        if ch.isdigit() and (i == 0 or not (line[i - 1].isalnum() or line[i - 1] == "_")):
            m = re.match(r"0[xX][0-9a-fA-F]+[uUlL]*|\d+[uUlL]*", line[i:])
            out.append(span("t-num", m.group(0)))
            i += len(m.group(0))
            continue
        if ch.isalpha() or ch == "_" or (lang == "ld" and ch == "/"):
            m = re.match(r"/DISCARD/|[A-Za-z_]\w*", line[i:])
            if m is None:
                out.append(html.escape(ch, quote=False))
                i += 1
                continue
            word = m.group(0)
            kws = {"c": C_KW, "ld": LD_KW, "sh": SH_KW}.get(lang, set())
            out.append(span("t-kw", word) if word in kws else html.escape(word, quote=False))
            i += len(word)
            continue
        out.append(html.escape(ch, quote=False))
        i += 1
    return "".join(out), in_block


def block_state_before(lines, lang, start):
    """第 start 行（1 起算）開始時，是不是在 /* */ 註解裡。"""
    in_block = False
    for line in lines[: start - 1]:
        _, in_block = paint_line(line, lang, in_block)
    return in_block


# ---------------------------------------------------------------- 指令解析
def parse_args(s):
    args = {}
    for tok in shlex.split(s):
        if "=" not in tok:
            raise BuildError(f"指令參數格式錯：{tok}")
        k, v = tok.split("=", 1)
        args[k] = v
    return args


def parse_ranges(s, maxn):
    ranges = []
    for part in s.split(","):
        a, _, b = part.partition("-")
        a = int(a)
        b = int(b) if b else a
        if not (1 <= a <= b <= maxn):
            raise BuildError(f"行號範圍 {part} 超出 1–{maxn}")
        ranges.append((a, b))
    return ranges


def ranges_text(ranges):
    return ",".join(f"{a}–{b}" if a != b else f"{a}" for a, b in ranges)


def render_listing(args, chap, ctx):
    path = args["path"]
    rev = args.get("rev", chap["rev"])
    lines = source_lines(path, rev)
    ranges = parse_ranges(args["lines"], len(lines))
    hot = {int(x) for x in args.get("hot", "").split(",") if x}
    covered = {n for a, b in ranges for n in range(a, b + 1)}
    if hot - covered:
        raise BuildError(f"{path}: 強調行 {sorted(hot - covered)} 不在節錄範圍 {args['lines']} 內")
    lang = lang_of(path)
    parts = []
    for k, (a, b) in enumerate(ranges):
        if k:
            parts.append('<span class="ln gap">…</span>')
        state = block_state_before(lines, lang, a)
        for n in range(a, b + 1):
            painted, state = paint_line(lines[n - 1], lang, state)
            cls = "ln hot" if n in hot else "ln"
            parts.append(f'<span class="{cls}" data-n="{n}">{painted}</span>')
    shown_rev = "工作目錄" if rev == "WT" else rev
    cap = html.escape(args.get("cap", ""), quote=False)
    label = f"{path}@{shown_rev}:{ranges_text(ranges)}"
    ctx["listings"].append((path, rev, ctx["cur_sec"]))
    return (f'<figure class="listing" data-src="{html.escape(path)}" data-rev="{rev}" '
            f'data-lines="{args["lines"]}"><figcaption>{html.escape(label, quote=False)}'
            f'{" — " + cap if cap else ""}</figcaption><pre>{"".join(parts)}</pre></figure>')


def run_meta(run):
    key, name = run.split("/", 1)
    meta = RUNS / key / f"{name}.json"
    if not meta.exists():
        raise BuildError(f"沒有實跑存檔 runs/{run}.json，先跑 python3 docs/_build/run.py {run}")
    return json.loads(meta.read_text(encoding="utf-8"))


def run_script(run):
    key, name = run.split("/", 1)
    path = RUNS / key / f"{name}.sh"
    if not path.exists():
        raise BuildError(f"沒有指令檔 runs/{run}.sh")
    text = path.read_text(encoding="utf-8").split("\n")
    head, body, seen = {}, [], False
    for line in text:
        if not seen:
            if line.strip() == "# ---":
                seen = True
            else:
                m = re.match(r"#\s*(\w+):\s*(.*)$", line)
                if m:
                    head[m.group(1)] = m.group(2).strip()
            continue
        body.append(line)
    while body and not body[-1].strip():
        body.pop()
    return head, body


def render_cmd(args, chap, ctx):
    run = args["run"]
    head, body = run_script(run)
    if head.get("rev") == "WT":
        where = "在 repo 根目錄貼上執行"
    else:
        where = "在本章 worktree 的根目錄貼上執行"
    tag = args.get("tag", where)
    if "start" in head and "tag" not in args:
        tag += f"（{head['start']}）"
    ctx["runs"].append(run)
    return (f'<div class="cmdblock" data-run="{run}"><div class="tag">{html.escape(tag, quote=False)}</div>'
            f'<pre class="cmd">{html.escape(chr(10).join(body), quote=False)}</pre></div>')


def render_out(args, chap, ctx):
    run = args["run"]
    meta = run_meta(run)
    key, name = run.split("/", 1)
    lines = (RUNS / key / f"{name}.txt").read_text(encoding="utf-8").split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    total = len(lines)
    if total == 0:
        raise BuildError(f"runs/{run}.txt 是空的")
    ranges = parse_ranges(args.get("lines", f"1-{total}"), total)
    marks = sorted(int(x) for x in args.get("marks", "").split(",") if x)
    covered = {n for a, b in ranges for n in range(a, b + 1)}
    if set(marks) - covered:
        raise BuildError(f"{run}: 編號行 {sorted(set(marks) - covered)} 不在輸出範圍內")
    mark_of = {n: MARKS[i] for i, n in enumerate(marks)}
    parts = []
    for k, (a, b) in enumerate(ranges):
        if k:
            parts.append('<span class="gap">...</span>')
        for n in range(a, b + 1):
            s = html.escape(lines[n - 1], quote=False)
            if n in mark_of:
                s += f'  <span class="mk">{mark_of[n]}</span>'
            parts.append(s)
    tag = args.get("tag", f"實際輸出（{meta['date']}）")
    note = args.get("note")
    if note is None and ranges != [(1, total)]:
        note = (f"節錄：只列出第 {ranges_text(ranges)} 行，完整輸出共 {total} 行"
                f"（存檔 docs/_build/runs/{run}.txt）。")
    ctx["runs"].append(run)
    ctx["dates"].append(meta["date"])
    out = (f'<div class="outblock" data-run="{run}" data-lines="{args.get("lines", f"1-{total}")}">'
           f'<div class="tag">{html.escape(tag, quote=False)}</div>'
           f'<pre class="out">{chr(10).join(parts)}</pre></div>')
    if note:
        out += f'<p class="outnote">{note}</p>'
    return out


# ---------------------------------------------------------------- 章的組裝
def split_source(text, key):
    parts = re.split(r"<!--(LEDE|BRIEF|FILES|BODY)-->", text)
    got = {parts[i]: parts[i + 1] for i in range(1, len(parts), 2)}
    for name in ("LEDE", "BRIEF", "FILES", "BODY"):
        if name not in got:
            raise BuildError(f"{key}: 原稿缺少 <!--{name}--> 段")
    return got


def scan_sections(key, body):
    """回傳 [(id, 節號, 標題純文字)]。"""
    num = BY_KEY[key]["num"] if key in BY_KEY else None
    out = []
    for k, m in enumerate(re.finditer(r'<h2 id="([^"]+)">(.*?)</h2>', body, re.S), 1):
        title = re.sub(r"<[^>]+>", "", m.group(2))
        out.append((m.group(1), f"{num}.{k}" if num else "", html.unescape(title)))
    return out


def scan_figures(key, body):
    """圖（手繪 SVG）與畫面（QEMU 截圖）分開編號：check_book.py 要求「圖」的數量等於 svg 數。"""
    num = BY_KEY[key]["num"] if key in BY_KEY else "?"
    out = {m.group(1): f"圖 {num}.{k}" for k, m in enumerate(re.finditer(r"@@FIG:([\w-]+)@@", body), 1)}
    out.update({m.group(1): f"畫面 {num}.{k}"
                for k, m in enumerate(re.finditer(r"@@SCR:([\w-]+)@@", body), 1)})
    return out


def load_all():
    srcs, secs, figs = {}, {}, {}
    for c in CHAPTERS:
        p = SRC / f"{c['key']}.body.html"
        if not p.exists():
            continue
        parts = split_source(p.read_text(encoding="utf-8"), c["key"])
        srcs[c["key"]] = parts
        secs[c["key"]] = scan_sections(c["key"], parts["BODY"])
        figs[c["key"]] = scan_figures(c["key"], parts["BODY"])
    return srcs, secs, figs


def resolve_refs(text, key, secs, figs):
    def sec(m):
        target = m.group(1)
        k, _, sid = target.rpartition("#")
        k = k or key
        if k not in secs:
            if k in BY_KEY:   # 後面的章還沒寫：先連到檔案與錨點，那一章寫好後重建就會帶出節號
                print(f"⚠ 參照 {target}：{k} 還沒有原稿，暫時只寫章名")
                return f'<a href="{BY_KEY[k]["file"]}#{sid}">{BY_KEY[k]["label"]}</a>'
            raise BuildError(f"參照 {target}：找不到章 {k} 的原稿")
        for i, no, _t in secs[k]:
            if i == sid:
                if k == key:
                    return f'<a href="#{sid}">{no}</a>'
                return f'<a href="{BY_KEY[k]["file"]}#{sid}">{BY_KEY[k]["label"]} 的 {no}</a>'
        raise BuildError(f"參照 {target}：{k} 沒有 id={sid} 的小節")

    def fig(m):
        target = m.group(1)
        k, _, fid = target.rpartition("#")
        k = k or key
        if fid not in figs.get(k, {}):
            raise BuildError(f"參照 {target}：找不到圖")
        href = f"#{fid}" if k == key else f'{BY_KEY[k]["file"]}#{fid}'
        prefix = "" if k == key else f'{BY_KEY[k]["label"]} 的'
        return f'<a href="{href}">{prefix}{figs[k][fid]}</a>'

    text = re.sub(r"@@S:([\w#-]+)@@", sec, text)
    text = re.sub(r"@@F:([\w#-]+)@@", fig, text)
    text = re.sub(r"@@(?:FIG|SCR):([\w-]+)@@", lambda m: figs[key][m.group(1)] if key in figs else "圖", text)
    return text


def inline_data(text):
    """@@DATA:figs/x.png@@ → data URI（頁面單檔自足，圖片也內嵌）。"""
    import base64

    def sub(m):
        f = BUILD / m.group(1)
        if not f.exists():
            raise BuildError(f"找不到圖檔 {m.group(1)}")
        return "data:image/png;base64," + base64.b64encode(f.read_bytes()).decode()
    return re.sub(r"@@DATA:([\w./-]+)@@", sub, text)


def render_body(body, chap, ctx, secs):
    sec_no = {i: no for i, no, _ in secs}

    def h2(m):
        sid = m.group(1)
        ctx["cur_sec"] = sid
        return f'<h2 id="{sid}"><span class="no">{sec_no[sid]}</span>{m.group(2)}</h2>'

    out = []
    for line in body.split("\n"):
        m = re.match(r'\s*<h2 id="([^"]+)">(.*?)</h2>\s*$', line)
        if m:
            out.append(h2(m))
            continue
        m = re.match(r"\s*@@([LCO]) (.*)@@\s*$", line)
        if m:
            args = parse_args(m.group(2))
            fn = {"L": render_listing, "C": render_cmd, "O": render_out}[m.group(1)]
            out.append(fn(args, chap, ctx))
            continue
        out.append(line)
    return "\n".join(out)


def number_marks(body, key):
    """<ol class="marks"> 緊接在輸出塊之後：每個 <li> 依序補上 ①②…，數量必須和輸出塊的編號一樣多。"""
    pat = re.compile(r'(<div class="outblock"(?:(?!<div class="outblock").)*?</pre></div>(?:<p class="outnote">.*?</p>)?)(\s*)'
                     r'<ol class="marks">(.*?)</ol>', re.S)
    count = 0

    def fix(m):
        nonlocal count
        count += 1
        n_marks = m.group(1).count('<span class="mk">')
        items = re.findall(r"<li>(.*?)</li>", m.group(3), re.S)
        if len(items) != n_marks:
            raise BuildError(f"{key}: 輸出塊有 {n_marks} 個編號，下方解讀有 {len(items)} 點")
        lis = []
        for i, it in enumerate(items):
            it = re.sub(r"^\s*<b>.</b>", "", it)
            lis.append(f"<li><b>{MARKS[i]}</b>{it}</li>")
        return m.group(1) + m.group(2) + '<ol class="marks">\n' + "\n".join(lis) + "\n</ol>"

    body = pat.sub(fix, body)
    if count != body.count('<ol class="marks">'):
        raise BuildError(f"{key}: 有 <ol class=\"marks\"> 不是緊接在輸出塊之後")
    return body


def nav(chap, bottom=False):
    prev, nxt = prev_next(chap["key"])
    cls = "chapnav bottom" if bottom else "chapnav"
    a = ['<a href="index.html">↑ 目錄</a>']
    a.append(f'<a href="{prev["file"]}">← 前章 {prev["label"]}：{prev["short"]}</a>' if prev
             else '<span class="off">← 沒有前章</span>')
    a.append(f'<a href="{nxt["file"]}">後章 → {nxt["label"]}：{nxt["short"]}</a>' if nxt
             else '<span class="off">後章 → Step 8：PS/2 鍵盤（尚未撰寫）</span>')
    return f'<nav class="{cls}">\n  ' + "\n  ".join(a) + "\n</nav>"


def filemap(chap, ctx, files_block, secs):
    sec_no = {i: no for i, no, _ in secs}
    desc, order, explicit = {}, [], {}
    for line in files_block.strip().split("\n"):
        if not line.strip():
            continue
        fields = [f.strip() for f in line.split("|")]
        path = fields[0]
        desc[path] = fields[1] if len(fields) > 1 else None
        if len(fields) > 2 and fields[2]:
            if fields[2] not in sec_no:
                raise BuildError(f"{chap['key']}: 檔案表 {path} 指定的小節 {fields[2]} 不存在")
            explicit[path] = fields[2]
        order.append(path)
    first = dict(explicit)
    revs = {}
    for path, rev, sec in ctx["listings"]:
        revs.setdefault(path, rev)
        if path not in first:
            first[path] = sec
    sec_index = {sid: i for i, sid in enumerate(sec_no)}
    paths = list(dict.fromkeys(list(first) + order))
    rows_paths = sorted(paths, key=lambda p: (sec_index.get(first.get(p), 10**6), paths.index(p)))
    prev, _ = prev_next(chap["key"])
    prev_rev = prev["rev"] if prev and chap["key"] != "pa" and prev["key"] != "pa" else None
    rows = []
    for path in rows_paths:
        sec = first.get(path)
        cell = f'<a href="#{sec}">{sec_no[sec]}</a>' if sec else "—"
        rev = revs.get(path) or ("WT" if path.startswith("docs/examples/") else chap["rev"])
        st = file_status(path, rev, prev_rev)
        code = f'<code class="new">{html.escape(path)}</code>' if st == "new" else f"<code>{html.escape(path)}</code>"
        if st == "mod":
            code += "（修改）"
        d = desc.get(path)
        if d is None:
            raise BuildError(f"{chap['key']}: 檔案表缺 {path} 的「做什麼」，請在 <!--FILES--> 段補一行")
        rows.append(f'<tr><td class="num">{cell}</td><td>{code}</td><td>{d}</td></tr>')
    return ('<div class="tablewrap"><table class="filemap">\n<tr><th>小節</th><th>檔案</th><th>做什麼</th></tr>\n'
            + "\n".join(rows) + "\n</table></div>")


def toolchain_line():
    return "QEMU 8.2.2、i686-elf-gcc 15.2.0、GNU binutils 2.45"


def build_chapter(chap, srcs, secs, figs):
    key = chap["key"]
    parts = srcs[key]
    ctx = {"listings": [], "runs": [], "dates": [], "cur_sec": None}
    body = resolve_refs(parts["BODY"], key, secs, figs)
    body = render_body(body, chap, ctx, secs[key])
    body = inline_data(body)
    lede = resolve_refs(parts["LEDE"].strip(), key, secs, figs)
    brief = resolve_refs(parts["BRIEF"].strip(), key, secs, figs)
    fm = filemap(chap, ctx, parts["FILES"], secs[key])
    snap = ""
    if key != "pa":
        wt = f"../myvibeos-{key}"
        snap = (f'<p class="snapshot">本章的節錄與輸出都對應 commit <code>{chap["rev"]}</code>。'
                f'要自己重現，先在 repo 根目錄開一個這個 commit 的 worktree，之後的指令都在那裡跑'
                f'（教材留在原本的目錄，不會跟著切走）：</p>\n'
                f'<div class="cmdblock" data-manual="snapshot"><div class="tag">在 repo 根目錄貼上執行</div>'
                f'<pre class="cmd">git worktree add --detach {wt} {chap["rev"]}\ncd {wt}</pre></div>\n'
                f'<p class="snapshot">看完回到 repo 根目錄，用 <code>git worktree remove {wt}</code> 收掉。</p>')
    hero = (f'<header class="hero">\n  <div class="badge"><span class="step">{chap["badge"]}</span>'
            f'<span class="phase">{chap["phase"]}</span></div>\n  <h1>{html.escape(chap["title"], quote=False)}</h1>\n'
            f'  <div class="lede">{lede}</div>\n'
            f'  <p class="small">這一章的檔案，依介紹的小節排列：</p>\n  {fm}\n'
            f'  <dl class="brief">\n{brief}\n  </dl>\n{snap}\n</header>')
    body = number_marks(body, key)
    content = hero + "\n" + body
    if "@@" in content:
        bad = re.findall(r"@@[^\n]{0,60}", content)
        raise BuildError(f"{key}: 還有沒處理的指令：{bad[:3]}")
    dates = sorted(set(ctx["dates"]))
    date_txt = f"實跑日期 {dates[-1]}" if dates else "本章沒有實跑輸出"
    footer = (f'本章節錄取自 commit <code>{chap["rev"]}</code>（<code>git show {chap["rev"]}:路徑</code>）；'
              f'輸出塊是實跑的存檔（<code>docs/_build/runs/{key}/</code>，{date_txt}，{toolchain_line()}）。'
              f'由 <code>docs/_build/build.py</code> 從 <code>docs/_build/src/{key}.body.html</code> 產生。')
    if key == "pa":
        footer = footer.replace(f'commit <code>{chap["rev"]}</code>（<code>git show {chap["rev"]}:路徑</code>）',
                                "各節錄標示的 commit 或教材範例（<code>docs/examples/</code>）")
    page = (TEMPLATE.replace("{{TITLE}}", f'myVibeOS {chap["label"]}：{chap["short"]}')
            .replace("{{NAV_TOP}}", nav(chap))
            .replace("{{CONTENT}}", content)
            .replace("{{NAV_BOTTOM}}", nav(chap, bottom=True))
            .replace("{{FOOTER}}", footer))
    (DOCS / chap["file"]).write_text(page, encoding="utf-8")
    return ctx


def build_page(name, title, secs, figs):
    """index.html、outline.html 這類不在章節鏈裡的頁面。"""
    text = (SRC / f"{name}.body.html").read_text(encoding="utf-8")
    text = resolve_refs(text, name, secs, figs)
    if "@@TOC@@" in text:
        text = text.replace("@@TOC@@", toc(secs))
    if "@@" in text:
        raise BuildError(f"{name}: 還有沒處理的指令")
    page = (TEMPLATE.replace("{{TITLE}}", title).replace("{{NAV_TOP}}", "")
            .replace("{{CONTENT}}", text).replace("{{NAV_BOTTOM}}", "")
            .replace("{{FOOTER}}", f"由 <code>docs/_build/build.py</code> 從 <code>docs/_build/src/{name}.body.html</code> 產生。"))
    (DOCS / f"{name}.html").write_text(page, encoding="utf-8")


def toc(secs):
    items = []
    for c in CHAPTERS:
        if c["key"] not in secs:
            items.append(f'<li class="later"><span>{c["badge"]}</span><span>{c["title"]}（撰寫中）</span></li>')
            continue
        rev = f'commit <code>{c["rev"]}</code>' if c["key"] != "pa" else "教材範例"
        items.append(f'<li><a href="{c["file"]}"><span class="tb">{c["badge"]}</span><span>'
                     f'<span class="tt">{c["title"]}</span><span class="td">{c["phase"]} · {rev}</span>'
                     f'</span></a></li>')
    for label, title in (("STEP 08", "PS/2 鍵盤驅動"), ("STEP 09", "實體記憶體管理（PMM）"),
                         ("STEP 10", "分頁 Paging"), ("STEP 11", "Heap 與 kmalloc"),
                         ("STEP 12", "互動式 Shell")):
        items.append(f'<li class="later"><span>{label}</span><span>{title}（程式還沒寫，'
                     f'做完那一步時隨 PR 加一章）</span></li>')
    return '<ol class="toc">\n' + "\n".join(items) + "\n</ol>"


def main():
    only = set(sys.argv[1:])
    srcs, secs, figs = load_all()
    try:
        for c in CHAPTERS:
            if c["key"] in srcs and (not only or c["key"] in only):
                build_chapter(c, srcs, secs, figs)
                print(f"built {c['file']}")
        for name, title in (("index", "myVibeOS 教材"), ("outline", "myVibeOS 教材大綱")):
            if (SRC / f"{name}.body.html").exists():
                build_page(name, title, secs, figs)
                print(f"built {name}.html")
    except BuildError as e:
        sys.exit(f"BUILD ERROR: {e}")


if __name__ == "__main__":
    main()
