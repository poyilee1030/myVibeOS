#!/usr/bin/env python3
"""check.py 的回歸測試：把已知的錯注入產生好的頁面，確認每一條規則都會抓到（紅），
沒注入時全過（綠）。改 check.py 的規則之前，先在這裡加一個現在會失敗的案例。

用法：python3 docs/_build/test_check.py      （要先跑過 build.py）
結束碼：0 = 全過、1 = 有規則沒抓到、2 = 環境有問題
"""
import re
import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check  # noqa: E402
from book import BY_KEY, DOCS  # noqa: E402

CHAP = BY_KEY["step01"]


def first_sub(pattern, repl, text):
    new, n = re.subn(pattern, repl, text, count=1, flags=re.S)
    if n != 1:
        raise RuntimeError(f"注入失敗：找不到 {pattern!r}")
    return new


# (名稱, 注入函式, 錯誤訊息裡應該出現的字)
CASES = [
    ("節錄改一個字", lambda t: first_sub(r'(<span class="ln( hot)?" data-n="55">.*?)xorw', r"\1xorl", t), "和原始檔不同"),
    ("節錄行號錯一行", lambda t: first_sub(r'data-n="52">', 'data-n="53">', t), "行號"),
    ("輸出改一個字", lambda t: first_sub(r'(<pre class="out">.*?)Hello, OS', r"\1Hello, 0S", t), "和存檔不同"),
    ("指令改一個字", lambda t: first_sub(r'(<pre class="cmd">make)', r"\1 -j", t), "和指令檔不同"),
    ("導讀卡少一格", lambda t: first_sub(r"<dt>這一章不講</dt><dd>.*?</dd>", "", t), "導讀卡"),
    ("pre 裡有裸露的 &", lambda t: first_sub(r'(<pre class="out">)', r"\1a & b\n", t), "裸露的 &"),
    ("面試框少到 2 個", lambda t: re.sub(r'<div class="ask">', '<div class="asx">', t, count=2), "面試怎麼答"),
    ("輸出編號與解讀數不符", lambda t: first_sub(r'(<ol class="marks">\n<li>.*?</li>)', r"\1<li>多一點</li>", t), "解讀"),
    ("節錄前沒有先跑一次", lambda t: first_sub(r"<h3>先跑一次：看 512 bytes 的頭和尾</h3>", "<h3>看 512 bytes 的頭和尾</h3>", t), "先跑一次"),
]
CASES.append(("沒有存檔的輸出塊",
              lambda t: first_sub(r"(<h2 id=\"why\">)", r'<pre class="out">假的輸出</pre>\1', t),
              "沒有對應的實跑存檔"))


CASES.append(("把推翻過的說法寫回去",
              lambda t: first_sub(r"(<h2 id=\"why\">)", r"<p>剩下的空間連切換到 <strong>protected mode</strong> 的程式都放不下</p>\1", t),
              "推翻過的說法"))


def main():
    page = DOCS / CHAP["file"]
    if not page.exists():
        print("先跑 python3 docs/_build/build.py", file=sys.stderr)
        sys.exit(2)
    original = page.read_text(encoding="utf-8")
    tmp = Path(tempfile.mkdtemp(prefix="test-check-"))
    check.DOCS = tmp
    failed = 0
    try:
        (tmp / CHAP["file"]).write_text(original, encoding="utf-8")
        errs, _ = check.check_chapter(CHAP)
        print(f"{'✓' if not errs else '✗'} 原始頁面全過" + ("" if not errs else f"：{errs}"))
        failed += bool(errs)
        for name, inject, expect in CASES:
            (tmp / CHAP["file"]).write_text(inject(original), encoding="utf-8")
            errs, _ = check.check_chapter(CHAP)
            hit = any(expect in e for e in errs)
            print(f"{'✓' if hit else '✗'} {name}：{'抓到' if hit else '沒抓到'}（{'; '.join(errs)[:80]}）")
            failed += not hit
    finally:
        shutil.rmtree(tmp)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
