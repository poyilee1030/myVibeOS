#!/usr/bin/env python3
"""逐章查驗產生出來的 docs/*.html（不信任 build.py，從成品頁面反查）。

用法：
  python3 docs/_build/check.py            # 檢查所有已產生的章
  python3 docs/_build/check.py step01     # 只檢查一章

結束碼：0 = 全過、1 = 有不合格、2 = 環境或參數有問題。
全書的連結、導覽鏈、SVG 結構另由 check_book.py 檢查。

每章檢查：
  1. HTML 標籤配對；<pre> 裡只有 span 標籤、沒有裸露的 & < >
  2. 每段程式節錄 unescape 後與 `git show <rev>:<path>` 的指定行逐字相同，行號連續且等於範圍
  3. 每段輸出與 runs/ 的存檔逐行相同；頁面上沒有「不是從存檔來的」輸出塊或指令塊
  4. 每個指令塊與 runs/<章>/<名字>.sh 的讀者指令逐字相同
  5. 頂部與底部導覽列；章首的檔案表與導讀卡三格（一句話／誰和誰互動／這一章不講）
  6. 收尾：常見錯誤（格網）→ 小結與下一步 → 自我測驗 3–5 題；面試框 3–5 個
  7. 有程式節錄的小節，第一段節錄之前要有「先跑一次」小標（<!--norun: 理由--> 可豁免）
  8. 正文中文字數 ≥ 3000（不含程式、輸出、SVG）
  9. claims.py 列的、已經查證推翻的說法沒有再出現
"""
import html
import re
import subprocess
import sys
from html.parser import HTMLParser
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from book import BY_KEY, CHAPTERS, DOCS, REPO, RUNS  # noqa: E402
from claims import GONE, squeeze  # noqa: E402

VOID = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr"}
MIN_CJK = 3000


class Balance(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.stack, self.errors = [], []

    def handle_starttag(self, tag, attrs):
        if tag not in VOID:
            self.stack.append((tag, self.getpos()[0]))

    def handle_startendtag(self, tag, attrs):
        pass

    def handle_endtag(self, tag):
        if tag in VOID:
            return
        if not self.stack:
            self.errors.append(f"第 {self.getpos()[0]} 行：多出 </{tag}>")
            return
        top, line = self.stack[-1]
        if top == tag:
            self.stack.pop()
        else:
            self.errors.append(f"第 {self.getpos()[0]} 行：</{tag}> 對到第 {line} 行的 <{top}>")
            if any(t == tag for t, _ in self.stack):
                while self.stack and self.stack[-1][0] != tag:
                    self.stack.pop()
                self.stack.pop()


def strip_tags(s):
    return html.unescape(re.sub(r"<[^>]+>", "", s))


def git_lines(path, rev):
    if rev == "WT":
        text = (REPO / path).read_text(encoding="utf-8")
    else:
        p = subprocess.run(["git", "-C", str(REPO), "show", f"{rev}:{path}"], capture_output=True, text=True)
        if p.returncode:
            return None
        text = p.stdout
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    return lines


def ranges(spec):
    out = []
    for part in spec.split(","):
        a, _, b = part.partition("-")
        out.append((int(a), int(b) if b else int(a)))
    return out


def script_body(run):
    key, name = run.split("/", 1)
    p = RUNS / key / f"{name}.sh"
    if not p.exists():
        return None
    lines = p.read_text(encoding="utf-8").split("\n")
    i = lines.index("# ---")
    body = lines[i + 1:]
    while body and not body[-1].strip():
        body.pop()
    return body


def check_chapter(chap):
    errs = []
    path = DOCS / chap["file"]
    if not path.exists():
        return [f"{chap['file']} 不存在"]
    page = path.read_text(encoding="utf-8")
    if not page.rstrip().endswith("</html>"):
        errs.append("缺 </html> 結尾")
    if "@@" in page:
        errs.append("頁面裡還有 @@ 指令殘留")

    # 1) 標籤配對、<pre> 內容
    b = Balance()
    b.feed(page)
    errs += b.errors[:10]
    if b.stack:
        errs.append(f"沒有關閉的標籤：{b.stack[-5:]}")
    for m in re.finditer(r"<pre\b[^>]*>(.*?)</pre>", page, re.S):
        inner = m.group(1)
        tags = set(re.findall(r"</?([a-zA-Z]+)", inner))
        if tags - {"span"}:
            errs.append(f"<pre> 裡出現 span 以外的標籤 {sorted(tags - {'span'})}")
        if re.search(r"&(?!(amp|lt|gt|quot|#\d+|#x[0-9a-fA-F]+);)", inner):
            errs.append("<pre> 裡有裸露的 &")
        text_only = re.sub(r"<[^>]+>", "", inner)
        if "<" in text_only or ">" in text_only:
            errs.append("<pre> 裡有裸露的 < 或 >")

    # 2) 程式節錄
    n_list = 0
    for m in re.finditer(r'<figure class="listing" data-src="([^"]+)" data-rev="([^"]+)" data-lines="([^"]+)">'
                         r"<figcaption>.*?</figcaption><pre>(.*?)</pre></figure>", page, re.S):
        n_list += 1
        src, rev, spec, inner = html.unescape(m.group(1)), m.group(2), m.group(3), m.group(4)
        lines = git_lines(src, rev)
        if lines is None:
            errs.append(f"節錄 {src}@{rev}：取不到原始檔")
            continue
        got = re.findall(r'<span class="ln( hot)?" data-n="(\d+)">(.*?)</span>(?=<span class="ln|$)', inner, re.S)
        want_ns = [n for a, bb in ranges(spec) for n in range(a, bb + 1)]
        got_ns = [int(n) for _, n, _ in got]
        if got_ns != want_ns:
            errs.append(f"節錄 {src}@{rev}:{spec}：行號 {got_ns[:3]}… 和範圍不符")
            continue
        for _, n, body in got:
            if strip_tags(body) != lines[int(n) - 1]:
                errs.append(f"節錄 {src}@{rev} 第 {n} 行和原始檔不同：{strip_tags(body)[:50]!r}")
                break
    if n_list != page.count('<figure class="listing"'):
        errs.append("有程式節錄的格式認不出來（不是 build.py 產生的？）")

    # 3) 輸出塊
    outs = re.findall(r'<div class="outblock" data-run="([^"]+)" data-lines="([^"]+)"><div class="tag">.*?</div>'
                      r'<pre class="out">(.*?)</pre></div>', page, re.S)
    if len(outs) != page.count('<pre class="out">'):
        errs.append("有輸出塊沒有對應的實跑存檔（pre.out 不在 data-run 的 outblock 裡）")
    for run, spec, inner in outs:
        key, name = run.split("/", 1)
        f = RUNS / key / f"{name}.txt"
        if not f.exists():
            errs.append(f"輸出 {run}：存檔不存在")
            continue
        saved = f.read_text(encoding="utf-8").split("\n")
        if saved and saved[-1] == "":
            saved.pop()
        shown = [ln for ln in inner.split("\n") if ln != '<span class="gap">...</span>']
        shown = [strip_tags(re.sub(r'  <span class="mk">.</span>$', "", ln)) for ln in shown]
        want = [saved[n - 1] for a, bb in ranges(spec) for n in range(a, bb + 1)]
        if shown != want:
            for i, (x, y) in enumerate(zip(shown, want)):
                if x != y:
                    errs.append(f"輸出 {run} 和存檔不同：{x[:50]!r} ≠ {y[:50]!r}")
                    break
            else:
                errs.append(f"輸出 {run} 行數和存檔不同（{len(shown)} ≠ {len(want)}）")

    # 3b) 輸出塊的編號與下方逐點解讀一樣多
    for m in re.finditer(r'<div class="outblock"(?:(?!<div class="outblock").)*?</pre></div>'
                         r'(?:<p class="outnote">.*?</p>)?\s*(<ol class="marks">(.*?)</ol>)?', page, re.S):
        n_mk = m.group(0).count('<span class="mk">')
        n_li = len(re.findall(r"<li>", m.group(2) or ""))
        if n_mk != n_li:
            errs.append(f"輸出塊有 {n_mk} 個編號，下方解讀有 {n_li} 點")

    # 4) 指令塊
    cmds = re.findall(r'<div class="cmdblock" data-(run|manual)="([^"]+)"><div class="tag">.*?</div>'
                      r'<pre class="cmd">(.*?)</pre></div>', page, re.S)
    if len(cmds) != page.count('<pre class="cmd">'):
        errs.append("有指令塊不是從 runs/ 的指令檔來的")
    for kind, run, inner in cmds:
        if kind == "manual":
            if run != "snapshot" or not re.fullmatch(r"git worktree add --detach \.\./myvibeos-\w+ [0-9a-f]{7}\n"
                                                      r"cd \.\./myvibeos-\w+", html.unescape(inner)):
                errs.append(f"手寫的指令塊只允許章首的 worktree 指令：{inner[:40]!r}")
            continue
        body = script_body(run)
        if body is None:
            errs.append(f"指令 {run}：指令檔不存在")
        elif html.unescape(inner).split("\n") != body:
            errs.append(f"指令 {run} 和指令檔不同")

    # 5) 導覽、章首
    if not re.search(r'<nav class="chapnav">', page) or not re.search(r'<nav class="chapnav bottom">', page):
        errs.append("缺頂部或底部的導覽列")
    if 'class="filemap"' not in page:
        errs.append("章首缺檔案表")
    brief = re.search(r'<dl class="brief">(.*?)</dl>', page, re.S)
    dts = [strip_tags(x).strip() for x in re.findall(r"<dt>(.*?)</dt>", brief.group(1), re.S)] if brief else []
    if dts != ["一句話", "誰和誰互動", "這一章不講"]:
        errs.append(f"導讀卡的三格應為 一句話／誰和誰互動／這一章不講，實際 {dts}")

    # 6) 收尾
    ids = re.findall(r'<h2 id="([^"]+)">', page)
    if "pitfalls" not in ids or "next" not in ids or ids.index("pitfalls") > ids.index("next"):
        errs.append("收尾應有 <h2 id=pitfalls>（常見錯誤）在 <h2 id=next>（小結與下一步）之前")
    elif ids[-1] != "next":
        errs.append("小結與下一步應是最後一節")
    if 'class="pitfalls"' not in page:
        errs.append("常見錯誤要用 .pitfalls 格網")
    nq = page.count('<details class="quiz">')
    if not 3 <= nq <= 5:
        errs.append(f"自我測驗應 3–5 題，實際 {nq}")
    na = page.count('<div class="ask">')
    if not 3 <= na <= 5:
        errs.append(f"面試怎麼答應 3–5 個，實際 {na}")
    for m in re.finditer(r'<div class="ask">\s*(<p[^>]*>)', page):
        if m.group(1) != '<p class="q">':
            errs.append("面試框的第一段要是 <p class=\"q\">題目")

    # 7) 先跑一次
    sections = re.split(r'(?=<h2 id=")', page)
    for sec in sections[1:]:
        sid = re.match(r'<h2 id="([^"]+)"', sec).group(1)
        first = sec.find('<figure class="listing"')
        if first < 0 or "<!--norun:" in sec:
            continue
        run_h3 = re.search(r"<h3[^>]*>先跑一次", sec)
        if not run_h3 or run_h3.start() > first:
            errs.append(f"小節 #{sid} 有程式節錄，但第一段節錄之前沒有「先跑一次」小標")

    # 8) 字數
    body = page.split("</header>", 1)[-1]
    body = re.sub(r"<(pre|svg|style|script)\b.*?</\1>", "", body, flags=re.S)
    cjk = len(re.findall(r"[一-鿿]", strip_tags(body)))
    if cjk < MIN_CJK:
        errs.append(f"正文中文字數 {cjk} < {MIN_CJK}")

    # 9) 推翻過的說法：內文、SVG 的字、aria-label 都查
    text = squeeze(strip_tags(page) + " " + html.unescape(" ".join(re.findall(r'aria-label="([^"]*)"', page))))
    for phrase in GONE.get(chap["key"], []):
        if squeeze(phrase) in text:
            errs.append(f"推翻過的說法又出現了：{phrase}")
    return errs, cjk


def main():
    only = sys.argv[1:]
    for a in only:
        if a not in BY_KEY:
            print(f"不認得的章：{a}", file=sys.stderr)
            sys.exit(2)
    failed = False
    for chap in CHAPTERS:
        if only and chap["key"] not in only:
            continue
        if not (DOCS / chap["file"]).exists():
            if only:
                print(f"{chap['file']}: 不存在")
                failed = True
            continue
        res = check_chapter(chap)
        errs, cjk = res if isinstance(res, tuple) else (res, 0)
        if errs:
            failed = True
            print(f"{chap['file']}: ✗ {len(errs)} 項（中文 {cjk} 字）")
            for e in errs:
                print(f"  - {e}")
        else:
            print(f"{chap['file']}: ✓（中文 {cjk} 字）")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
