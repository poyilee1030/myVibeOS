#!/usr/bin/env python3
"""check-docs.py 各條規則的回歸測試:每個案例都是一個「該紅 / 該綠」的已知樣本。

用法: python3 scripts/test_check_docs.py      離開碼 0 = 全過;1 = 有案例不符。
新增或修改 check-docs.py 的規則時,先在這裡加一個現在會失敗的案例(紅),再改規則(綠)。
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("check_docs", os.path.join(HERE, "check-docs.py"))
cd = importlib.util.module_from_spec(spec)
sys.dont_write_bytecode = True
spec.loader.exec_module(cd)


def flagged(check, html, name="docs/step2-detail.html"):
    cd.fails.clear()
    check(name, html)
    return bool(cd.fails)


def asm(body):
    return f"<pre><code>xorw %ax, %ax\n{body}</code></pre>"


RED, GREEN = True, False
CASES = [
    # --- check 6:組語引用未定義符號 ---
    ("mov 不帶後綴", cd.check_undefined_symbols, asm("mov %dl, boot_drive"), RED),
    ("movb 帶後綴", cd.check_undefined_symbols, asm("movb %dl, boot_drive"), RED),
    ("lgdt 的運算元", cd.check_undefined_symbols, asm("lgdt gdt_descriptor"), RED),
    ("lidt 的運算元", cd.check_undefined_symbols, asm("lidt idt_ptr"), RED),
    ("lea 的來源", cd.check_undefined_symbols, asm("lea msg_ok, %si"), RED),
    *[(f"{j} 的目標", cd.check_undefined_symbols, asm(f"{j} nowhere_label"), RED)
      for j in ("jge", "jle", "js", "jns", "jo", "jp", "jecxz", "lcall", "jne")],
    ("兩個字母的 label", cd.check_undefined_symbols, asm("jmp ok"), RED),
    ("單字母是教學示意,放行", cd.check_undefined_symbols, asm("call f"), GREEN),
    ("有定義就放行", cd.check_undefined_symbols, asm("lgdt gdt_descriptor\ngdt_descriptor:\n.word 0"), GREEN),
    ("暫存器不是符號", cd.check_undefined_symbols, asm("movw %ax, %ds\nlea 4(%esp), %eax"), GREEN),
    # --- check 1:帶 $ 的多行指令 ---
    ("背景執行的 & 不是續行", cd.check_prompt_multiline, "<pre>$ ls &amp;</pre>", GREEN),
    ("分號結尾是完整指令", cd.check_prompt_multiline, "<pre>$ cd /tmp;</pre>", GREEN),
    ("管線斷在行尾", cd.check_prompt_multiline, "<pre>$ cat foo |\n  grep x</pre>", RED),
    ("&amp;&amp; 斷在行尾", cd.check_prompt_multiline, "<pre>$ make &amp;&amp;\n  make run</pre>", RED),
    ("反斜線續行", cd.check_prompt_multiline, "<pre>$ ls \\\n  -l</pre>", RED),
    # --- check 2:§n-m 連結 ---
    ("連到 h4 的子節", cd.check_subsection_anchor, '<h4 id="s41">4-1 標題</h4><a href="#s41">§4-1</a>', GREEN),
    ("連到 h3 的子節", cd.check_subsection_anchor, '<h3 id="s41">4-1 標題</h3><a href="#s41">§4-1</a>', GREEN),
    ("連到父節", cd.check_subsection_anchor, '<h2 id="boots">4 父節</h2><a href="#boots">§4-1</a>', RED),
    ("連到別的子節", cd.check_subsection_anchor, '<h3 id="s42">4-2 別節</h3><a href="#s42">§4-1</a>', RED),
    # --- check 7:linker script 的進入點 ---
    ("ENTRY 是 C 函式", cd.check_linker_contract,
     "<pre>ENTRY(kernel_main)\nSECTIONS { .text : { *(.text) } }</pre><pre>void kernel_main(void) {\n}</pre>", GREEN),
    ("ENTRY 是組語 label", cd.check_linker_contract,
     "<pre>ENTRY(_start)\nSECTIONS { .text : { *(.text) } }</pre><pre>_start:\n  cli</pre>", GREEN),
    ("ENTRY 哪裡都沒定義", cd.check_linker_contract,
     "<pre>ENTRY(_start)\nSECTIONS { .text : { *(.text) } }</pre>", RED),
]

bad = 0
for name, check, html, want in CASES:
    got = flagged(check, html)
    if got != want:
        bad += 1
        print(f"✗ {check.__name__}: {name} —— 應該{'紅' if want else '綠'},實際{'紅' if got else '綠'}")
print(f"{len(CASES) - bad}/{len(CASES)} 通過")
sys.exit(1 if bad else 0)
