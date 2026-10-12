#!/usr/bin/env python3
# =============================================================================
# check-docs.py — docs/*.html 的結構檢查
# =============================================================================
#
# 【這支腳本在解什麼問題】
#  教材頁面的缺口分兩種:
#    (a) 事實錯誤   —— 要靠查證(跑指令、比對原始碼)
#    (b) 結構性斷點 —— 讀者照做會失敗,但寫的人看不見
#  這支腳本只管 (b),而且只管「機械上判定得出來」的那幾類。
#  每一條規則背後都有一個真實踩過的案例(見各 check 的 WHY)。
#
# 【用法】
#  python3 scripts/check-docs.py          # 檢查 docs/*.html
#  python3 scripts/check-docs.py --list   # 附帶列出需人工複核的項目
#  離開碼 0 = 全過;1 = 有 FAIL。
# =============================================================================

import html
import re
import sys
import glob
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCS = os.path.join(ROOT, "docs")

fails = []
infos = []


def fail(f, msg, quote=""):
    fails.append((os.path.basename(f), msg, quote))


def info(f, msg, quote=""):
    infos.append((os.path.basename(f), msg, quote))


def strip_tags(s):
    return re.sub(r"<[^>]+>", "", s)


def line_of(text, idx):
    return text[:idx].count("\n") + 1


# -----------------------------------------------------------------------------
# check 1:帶 $ 提示符的多行指令(照抄會失敗)
#
# WHY: 讀者反白複製時,開頭的 "$ " 會一起被複製。單行指令貼進 bash 只是
#      "$: command not found";但多行指令(以 \ / do / then / { / ; 結尾)
#      會讓 bash 把後續行當成新命令,噴 "syntax error near unexpected token".
#      真實案例:step0 §3 的六工具檢查指令,使用者照抄後噴 syntax error。
# 規則:<pre> 區塊內,以 "$ " 開頭且以續行/區塊開啟符號結尾的行。
# -----------------------------------------------------------------------------
# 行尾留著這些,shell 就會等下一行:反斜線、管線、&& / ||、do/then、{。
# (單獨的 ; 與 & 都是完整指令的結尾,不算續行。)
CONT_END = re.compile(r"(\\|\|\|?|&&|\bdo\b|\bthen\b|\{)\s*$")


def check_prompt_multiline(f, text):
    for m in re.finditer(r"<pre[^>]*>(.*?)</pre>", text, re.S):
        block = html.unescape(strip_tags(m.group(1)))   # 先還原 &amp; 之類,否則 ; 會被當成行尾
        base = line_of(text, m.start())
        for i, raw in enumerate(block.split("\n")):
            line = raw.strip()
            if line.startswith("$ ") and CONT_END.search(line):
                fail(f, f"~L{base}: 帶 $ 提示符的多行指令,照抄會 syntax error",
                     line[:72])


# -----------------------------------------------------------------------------
# check 2:子節引用(§n-m)卻連到父節錨點
#
# WHY: 名詞表寫「§4-5」讓讀者以為會跳到 4-5 小節,但 <h3> 沒有 id,
#      連結只好退回父節 #boots,讀者落在 §4 頂端要自己往下捲。
#      真實案例:step1 名詞表的 §4-3/§4-4/§4-5/§7-2。
#      注意:一般的「錨點是否存在」檢查會放行這一類——id 確實存在,
#      只是指向錯的地方。這正是為什麼需要這條額外規則。
# 規則:href="#X">§n-m 形式的連結,目標 X 必須是某個 <h3 id="X">。
# -----------------------------------------------------------------------------
def check_subsection_anchor(f, text):
    # 子節標題 = 帶 id 的 <h3>/<h4>,文字以「n-m」開頭
    subs = {m.group(1): strip_tags(m.group(2)).strip()
            for m in re.finditer(r'<h[34][^>]*\bid="([^"]+)"[^>]*>(.*?)</h[34]>', text, re.S)}
    for m in re.finditer(r'href="#([A-Za-z0-9_-]+)"[^>]*>\s*§(\d+)-(\d+)', text):
        target, sec, sub = m.group(1), m.group(2), m.group(3)
        if target not in subs:
            fail(f, f"~L{line_of(text, m.start())}: §{sec}-{sub} 連到 #{target},"
                    f"但那不是子節標題(<h3>/<h4> id),會落在父節開頭",
                 f'href="#{target}">§{sec}-{sub}')
        elif not re.match(rf"{sec}-{sub}(?!\d)", subs[target]):
            fail(f, f"~L{line_of(text, m.start())}: §{sec}-{sub} 連到 #{target},"
                    f"但那一節是「{subs[target][:20]}」", f'href="#{target}">§{sec}-{sub}')


# -----------------------------------------------------------------------------
# check 3:工具/旗標對照表裡用了無前綴的工具名
#
# WHY: 讀者在 Step 0 辛苦建了一整套 i686-elf-*,頁面卻在「工具|旗標|作用」
#      表裡寫沒有前綴的 as / ld / objcopy。兩種讀法都說得通,打錯就失敗;
#      而且對照 Makefile,無前綴的那個是錯的。
#      真實案例:step1 §6 的三個工具表。
# 規則:表格儲存格 <td><code>TOOL</code></td>,TOOL 屬於工具鏈但沒前綴。
#      (只查表格,避免內文敘述「as 是組譯器」的假陽性。)
# -----------------------------------------------------------------------------
BARE_TOOLS = {"as", "ld", "objcopy", "objdump", "readelf", "gcc", "nm", "ar"}


def check_bare_toolnames(f, text):
    for m in re.finditer(r"<td>\s*<code>([a-z]+)</code>\s*</td>", text):
        tool = m.group(1)
        if tool in BARE_TOOLS:
            fail(f, f"~L{line_of(text, m.start())}: 工具表裡的 <code>{tool}</code> "
                    f"沒有 i686-elf- 前綴(Makefile 用的是有前綴的版本)",
                 m.group(0))


# -----------------------------------------------------------------------------
# check 4:互動對照的 data-k 落單
#
# WHY: 頁面承諾「把滑鼠移到任一段,對應的另一半會同步點亮」,但某個 key
#      只出現一次就沒有另一半,點下去毫無反應,讀者以為頁面壞了。
#      真實案例:step1 的 data-k="sig"(55 aa),整章最強調的兩個 byte。
# 規則:同一檔案內,每個 data-k 至少要出現 2 次。
# -----------------------------------------------------------------------------
def check_datak_pairs(f, text):
    # 先剝掉 <script>:頁尾的 hover 腳本裡有 'data-k="' + el.dataset.k + '"'
    # 這種字串拼接,會被當成一個 key 而誤報。
    body = re.sub(r"<script\b.*?</script>", "", text, flags=re.S)
    keys = re.findall(r'data-k="([^"]+)"', body)
    if not keys:
        return
    from collections import Counter
    for k, n in Counter(keys).items():
        if n < 2:
            fail(f, f'data-k="{k}" 只出現 1 次,hover 對照沒有另一半',
                 f'data-k="{k}"')


# -----------------------------------------------------------------------------
# check 5(INFO):宣稱可驗證的地方,人工複核清單
#
# WHY: 「readelf -S 可驗證 msg 位址」——實測 readelf -S 印不出符號位址,
#      要 nm。這類「指令與宣稱不匹配」機器判不出來,只能列出來請人跑一次。
#      同理,終端輸出區塊可能被重新排版成程式不會產生的樣子
#      (數字全對、版面是編的),也必須靠實跑比對。
# -----------------------------------------------------------------------------
VERIFY_CMDS = ("readelf", "objdump", "nm ", "xxd", "hexdump", "pmemsave")


def check_verify_claims(f, text):
    for m in re.finditer(r"<pre[^>]*>(.*?)</pre>", text, re.S):
        block = strip_tags(m.group(1))
        for cmd in VERIFY_CMDS:
            if cmd in block:
                first = next((l.strip() for l in block.split("\n")
                              if cmd in l), "")
                info(f, f"~L{line_of(text, m.start())}: 含驗證指令,"
                        f"請實跑比對輸出格式", first[:72])
                break




# -----------------------------------------------------------------------------
# check 6:組語區塊引用了「同一頁從未定義」的符號
#
# WHY: 頁面把原始檔切成片段展示,卻沒說那是節錄。讀者把頁面上的組語全部
#      抄下來組譯,會拿到一串 undefined symbol——「讀得懂,做不完」。
#      真實案例:step2 用了 boot_drive / retry_count / msg_ok / read_fail /
#      s2_print / msg_hello 六個符號,全頁沒有任何一處定義它們
#      (真實 stage2.S 有 70 行,頁面只展示了 2 行)。
# 規則:掃 <pre> 裡的組語,收集「定義」(label: 與 .set NAME)與「引用」
#      (跳躍/呼叫的目標、$NAME 立即數、mov 的裸符號運算元),回報只有
#      引用沒有定義的符號。
# -----------------------------------------------------------------------------
# 所有條件/無條件跳躍(j 開頭)、call/lcall、loop 系列
JUMP_REF = re.compile(
    r"\b(?:l?call[lw]?|j[a-z]{1,5}|loop[a-z]*)\s+"
    r"([A-Za-z_][A-Za-z0-9_]*)\b")
IMM_REF = re.compile(r"\$([A-Za-z_][A-Za-z0-9_]*)\b")
# 兩個運算元、其中一邊是裸符號(= 記憶體位址)。後綴 b/w/l 可有可無。
TWO_OPS = r"(?:mov|lea|add|sub|and|or|xor|cmp|test|adc|sbb)[bwl]?"
MEM_REF = re.compile(rf"\b{TWO_OPS}\s+(?:(?:%\w+|\$[\w()+-]+),\s*([a-z_][a-z0-9_]*)\b|"
                     r"([a-z_][a-z0-9_]*),\s*%\w+)")
ONEOP_REF = re.compile(r"\b(?:dec|inc|neg|not|mul|div|push|pop|lgdt|lidt|sgdt|sidt)[bwl]?\s+"
                       r"([a-z_][a-z0-9_]*)\s*$", re.M)
LABEL_DEF = re.compile(r"^\s*([A-Za-z_][A-Za-z0-9_]*):", re.M)
SET_DEF = re.compile(r"\.set\s+([A-Za-z_][A-Za-z0-9_]*)")
# C preprocessor:  #define PIC_IRQ_BASE 32
CPP_DEFINE = re.compile(r"^\s*#\s*define\s+([A-Za-z_][A-Za-z0-9_]*)", re.M)
# linker script:  __bss_start = .;
LDS_DEF = re.compile(r"^\s*([A-Za-z_][A-Za-z0-9_]*)\s*=\s*[.\w]", re.M)
# C 函式定義:  void kernel_main(void) {
CFUNC_DEF = re.compile(r"\b(?:void|int|static\s+\w+|uint\d+_t)\s+\**"
                       r"([A-Za-z_][A-Za-z0-9_]*)\s*\(")


# 只有含 x86 暫存器的區塊才算組語。少了這道閘,shell 區塊的 $PREFIX、
# Makefile 的 $$size 都會被 IMM_REF 當成「未定義的組語符號」而誤報。
X86_REG = re.compile(r"%(?:e?(?:ax|bx|cx|dx|si|di|sp|bp)|[abcd][hl]|"
                     r"[cdefgs]s|cr\d)\b")


def check_undefined_symbols(f, text):
    asm, allblk, cpp_defs = [], [], set()
    for m in re.finditer(r"<pre[^>]*>(.*?)</pre>", text, re.S):
        blk = strip_tags(m.group(1))
        # 去掉 C 風格與 # 註解,避免把說明文字當程式碼
        blk = re.sub(r"/\*.*?\*/", "", blk, flags=re.S)
        # 先把 #define 收走再剝 # 註解 —— 否則 `#define FOO 1` 會被當成註解整行
        # 刪掉,之後組語裡的 $FOO 就成了「未定義符號」的假陽性。
        cpp_defs.update(CPP_DEFINE.findall(blk))
        blk = re.sub(r"#.*$", "", blk, flags=re.M)
        allblk.append(blk)
        if X86_REG.search(blk):       # ← 只有含暫存器的區塊算「引用來源」
            asm.append(blk)
    src = "\n".join(asm)
    if not src:                   # 這一頁沒有組語,跳過
        return

    # 定義從「所有」區塊收集,而且不只組語標籤——一個符號可以合法地
    # 定義在三個地方,少算任何一種都會誤報:
    #   ① 組語標籤 / .set 常數
    #   ② linker script 匯出的符號(如 __bss_start = .;)
    #   ③ C 函式(組語 call 它,但它定義在 .c 檔;如 kernel_main)
    alls = "\n".join(allblk)
    defined = set(LABEL_DEF.findall(alls)) | set(SET_DEF.findall(alls))
    defined |= set(LDS_DEF.findall(alls)) | set(CFUNC_DEF.findall(alls)) | cpp_defs
    refs = set(JUMP_REF.findall(src)) | set(IMM_REF.findall(src))
    for a, b in MEM_REF.findall(src):
        refs.add(a or b)
    refs |= set(ONEOP_REF.findall(src))

    # 數字區域標籤(1b/2f/1:)不算符號;單字母是 cdecl 之類的教學示意
    # (pushl b / call f),不是真要讀者組譯的程式碼。
    refs = {r for r in refs if not r[0].isdigit() and len(r) > 1}
    missing = sorted(r for r in refs if r not in defined)
    for sym in missing:
        fail(f, f"組語引用了同一頁從未定義的符號 `{sym}`"
                f"(讀者照抄會 undefined symbol)", sym)




# -----------------------------------------------------------------------------
# check 7:linker script 引用的進入點 / 自訂段,組語那端從未出現
#
# WHY: check 6 只看組語區塊裡的「引用」(call/jmp/$sym/mov)。但有一種洞它抓不到:
#      頁面在 linker script 裡寫了 ENTRY(_stage2) 與 *(.text.boot),整章反覆強調
#      「_stage2 一定落在 0x7E00」——組語那一半(.section .text.boot / _stage2:)
#      卻從未出現。讀者知道要達成什麼,卻不知道在 .S 裡要打哪幾個字。
#      真實案例:step4 的 _stage2 出現 7 次、0 處定義;.text.boot 出現 7 次、
#      0 處 .section .text.boot。
# 規則:凡 linker script 出現 ENTRY(X),X 必須有 `X:` 標籤;
#      凡 *(自訂段) 被排版(排除 .text/.data/.bss/.rodata/COMMON 等標準段),
#      該段名必須有對應的 `.section 段名`。
# -----------------------------------------------------------------------------
ENTRY_REF = re.compile(r"\bENTRY\s*\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
SECT_REF = re.compile(r"\*\(\s*(\.[A-Za-z0-9_.]+)\s*\)")
SECT_DEF = re.compile(r"\.section\s+(\.[A-Za-z0-9_.]+)")
# 這些是連結器/編譯器自動產生的標準段,不需要 .S 裡自己宣告
STD_SECTIONS = {".text", ".data", ".bss", ".rodata", ".comment", ".eh_frame",
                ".note", ".symtab", ".strtab", ".shstrtab", ".init", ".fini"}


def check_linker_contract(f, text):
    blocks = [strip_tags(m.group(1))
              for m in re.finditer(r"<pre[^>]*>(.*?)</pre>", text, re.S)]
    alls = "\n".join(blocks)
    if "SECTIONS" not in alls:        # 這一頁沒有 linker script
        return

    # 進入點可以是組語 label,也可以是 C 函式(與 check 6 的「定義」同一套標準)
    labels = set(LABEL_DEF.findall(alls)) | set(CFUNC_DEF.findall(alls))
    sections = set(SECT_DEF.findall(alls))

    for sym in set(ENTRY_REF.findall(alls)):
        if sym not in labels:
            fail(f, f"linker script 寫了 ENTRY({sym}),但頁面從未展示 `{sym}:` "
                    f"這個標籤——讀者不知道 .S 裡要怎麼寫", f"ENTRY({sym})")

    for sec in set(SECT_REF.findall(alls)):
        if sec in STD_SECTIONS or sec in sections:
            continue                  # 標準段不必自己宣告;已宣告的也放行
        # 自訂段(如 .text.boot)必須在某個 .S 裡用 .section 建出來
        fail(f, f"linker script 排版了自訂段 `*({sec})`,但頁面從未展示 "
                f"`.section {sec}`——組語那一半缺席", f"*({sec})")




# =============================================================================
# 以下 check 9–12 對應教材規範(incremental-html-textbook skill)的硬性條目。
# (原 check 8「make 前要說 repo 已走到 Step N」已由 check 12 的重現指令取代。)
# 頁面上的契約(markup):
#   <meta name="vibeos-commit" content="HASH">   step1~7 章:本章程式碼的快照點
#   <pre class="cmd" data-cwd="…">               讀者要貼上執行的指令(不帶 $)
#   <pre class="term">                           真跑出來的輸出
#   <pre class="illus">                          示意(公式、反組譯視角、假想範例),非 repo 原始碼
#   <pre data-src="path:起-迄">                   repo 原始碼節錄,逐字比對 vibeos-commit 的該段
#     節錄內可用 <span class="ann">…</span> 加教學註解(不比對、版面上與原始碼註解區隔),
#     <span class="elide">…</span> 單獨成行表示「中間省略」。
# =============================================================================
STEP_FILE = re.compile(r"step(\d+)-detail\.html$")


def step_no(f):
    m = STEP_FILE.search(os.path.basename(f))
    return int(m.group(1)) if m else None


def chapter_commit(text):
    m = re.search(r'<meta name="vibeos-commit" content="([0-9a-f]{7,40})">', text)
    return m.group(1) if m else None


# -----------------------------------------------------------------------------
# check 9:每個 <pre> 都要表明身分;data-src 節錄必須逐字對得上原始檔
#
# WHY: step5~7 的節錄把 (uint8_t) 轉型拿掉、把 PIT_HZ / IDT_ENTRIES / CODE_SEL
#      換成字面值 100 / 256 / 0x08——讀者照抄會得到一份「看起來一樣、其實不同」
#      的程式碼,而用眼睛核對抓不到。節錄也從未標過出處行號。
# 規則:<pre> 必須是 cmd / term / illus 之一,或帶 data-src。data-src 節錄的
#      每一行(去掉 ann/elide、空白正規化)都要依序出現在該檔該段,且首行 = 起、
#      末行 = 迄。原始碼行尾的註解可以省略不抄。
# -----------------------------------------------------------------------------
_src_cache = {}


def git_lines(commit, path):
    key = (commit, path)
    if key not in _src_cache:
        import subprocess
        r = subprocess.run(["git", "-C", ROOT, "show", f"{commit}:{path}"],
                           capture_output=True, text=True)
        _src_cache[key] = r.stdout.split("\n") if r.returncode == 0 else None
    return _src_cache[key]


def _norm(s):
    return " ".join(s.split())


def _code_part(s):
    """去掉行尾註解:/* … */、// …、以及前面有空白的 # …(GAS / Makefile)。"""
    s = re.sub(r"/\*.*?\*/\s*$", "", s)
    s = re.sub(r"/\*.*$", "", s)          # 跨行註解的開頭
    s = re.sub(r"\s//.*$", "", s)
    s = re.sub(r"(?<=\S)\s+#.*$", "", s)
    return _norm(s)


def check_pre_provenance(f, text):
    commit = chapter_commit(text)
    for m in re.finditer(r"<pre([^>]*)>(.*?)</pre>", text, re.S):
        attrs, body, ln = m.group(1), m.group(2), line_of(text, m.start())
        cls = re.search(r'class="([^"]*)"', attrs)
        cls = set(cls.group(1).split()) if cls else set()
        src = re.search(r'data-src="([^":]+):(\d+)-(\d+)"', attrs)
        if cls & {"cmd", "term", "illus"}:
            if "cmd" in cls and "data-cwd" not in attrs:
                fail(f, f"~L{ln}: 指令塊沒有 data-cwd(讀者不知道在哪個目錄跑)")
            continue
        if not src:
            fail(f, f"~L{ln}: <pre> 沒有表明身分(cmd / term / illus / data-src)",
                 strip_tags(body).strip().split("\n")[0][:60])
            continue
        if not commit:
            fail(f, f"~L{ln}: 有 data-src 節錄,但頁面沒有 vibeos-commit")
            continue
        path, a, b = src.group(1), int(src.group(2)), int(src.group(3))
        lines = git_lines(commit, path)
        if lines is None or not (1 <= a <= b <= len(lines)):
            fail(f, f"~L{ln}: data-src {path}:{a}-{b} 在 {commit} 不存在或超出範圍")
            continue
        if 'data-note="' not in attrs:
            fail(f, f"~L{ln}: data-src 節錄沒有 data-note(外框要標「檔名:起–迄 — 說明」)")
        for msg in excerpt_mismatches(body, lines, a, b):
            fail(f, f"~L{ln}: {path}:{a}-{b} {msg[0]}", msg[1])


ELIDE = "\0ELIDE"
CPP_DIRECTIVE = re.compile(r"#\s*(define|include|if|ifdef|ifndef|endif|else|elif|undef|pragma)\b")


def code_mask(lines):
    """每一行是否含程式碼(False = 空行或整行都是註解)。跨行 /* */ 會被追蹤。"""
    mask, in_block = [], False
    for raw in lines:
        s, out = raw, ""
        while s:
            if in_block:
                k = s.find("*/")
                if k < 0:
                    s = ""
                else:
                    s, in_block = s[k + 2:], False
            else:
                k = s.find("/*")
                if k < 0:
                    out, s = out + s, ""
                else:
                    out, s, in_block = out + s[:k], s[k + 2:], True
        out = re.sub(r"//.*$", "", out).strip()
        if out.startswith("#") and not CPP_DIRECTIVE.match(out):
            out = ""                      # GAS / Makefile 的整行 # 註解
        mask.append(bool(out))
    return mask


def excerpt_mismatches(body, lines, a, b):
    """回傳 [(訊息, 引文)]。規則:
       - 節錄的每一行依序對到 a..b 裡的一行(全等,或等於「去掉行尾註解」的版本)
       - 首行對 a、末行對 b
       - 跳過的原始碼行若含程式碼,節錄裡那個位置必須有 elide 標記"""
    import html as _html
    body = re.sub(r'<span class="ann">.*?</span>', "", body, flags=re.S)
    body = re.sub(r'^\s*<span class="elide">.*?</span>\s*$', ELIDE, body, flags=re.M)
    items = []
    for l in _html.unescape(strip_tags(body)).split("\n"):
        if l.strip() == ELIDE:
            items.append(ELIDE)
        elif _norm(l):
            items.append(_norm(l))
    rng, mask = lines[a - 1:b], code_mask(lines)[a - 1:b]
    i, hits, elided, out = 0, [], False, []
    for e in items:
        if e == ELIDE:
            elided = True
            continue
        j = i
        while j < len(rng) and not (e == _norm(rng[j]) or e == _code_part(rng[j])):
            j += 1
        if j == len(rng):
            return out + [("節錄行在這段裡找不到(或順序不對)", e[:72])]
        skipped = [k for k in range(i, j) if mask[k]]
        if skipped and hits and not elided:
            out.append((f"第 {a + skipped[0]} 行起被略過的程式碼沒有標 elide", e[:72]))
        hits.append(j)
        i, elided = j + 1, False
    if hits and (hits[0] != 0 or hits[-1] != len(rng) - 1):
        out.append((f"標示的範圍和內容不一致,節錄實際是 {a + hits[0]}-{a + hits[-1]}", ""))
    return out


# -----------------------------------------------------------------------------
# check 10:輸出塊裡混了指令
#
# WHY: 「$ make run」和它的輸出擠在同一個 term 塊裡,章裡到底有幾條要讀者跑的
#      指令就數不出來,也就沒辦法逐條實跑核對。指令一律放進 pre.cmd。
# -----------------------------------------------------------------------------
def check_term_has_no_cmd(f, text):
    for m in re.finditer(r'<pre[^>]*class="[^"]*\bterm\b[^"]*"[^>]*>(.*?)</pre>', text, re.S):
        for l in strip_tags(m.group(1)).split("\n"):
            if l.strip().startswith("$ "):
                fail(f, f"~L{line_of(text, m.start())}: 輸出塊裡有指令,應拆到 pre.cmd",
                     l.strip()[:60])
                break


# -----------------------------------------------------------------------------
# check 11:頁寬統一 1080px(max-width:67.5rem)
# -----------------------------------------------------------------------------
def check_page_width(f, text):
    if not re.search(r"max-width:\s*67\.5rem", text):
        fail(f, "最外層容器沒有 max-width:67.5rem(全書頁寬統一 1080px)")


# -----------------------------------------------------------------------------
# check 12:step 章的硬性元件——手繪 SVG 機制圖、自我測驗、快照點與重現指令
#
# WHY: 實測輸出是「給讀者看的證據」,不等於讀者能自己重現。repo 一路往前走,
#      直接在 main 上 make 只會得到最新一章的畫面。每章都要給出切回本章快照
#      的指令,而且 hash 要和頁面宣告的 vibeos-commit 一致。
#      (這條取代舊的 check 8:「說一句已經走到 Step N」只是免責,不是路。)
# -----------------------------------------------------------------------------
def check_step_chapter(f, text):
    n = step_no(f)
    if not n:                         # 目錄頁與 step0(工具鏈)不適用
        return
    if not re.search(r'<svg\b[^>]*role="img"', text):
        fail(f, "沒有任何手繪 inline SVG 機制圖(全景旅程圖)")
    if '<details class="quiz"' not in text:
        fail(f, "沒有自我測驗(<details class=\"quiz\">)")
    commit = chapter_commit(text)
    if not commit:
        fail(f, "沒有 <meta name=\"vibeos-commit\">(本章程式碼的快照點)")
        return
    sw = re.search(r'<pre class="cmd"[^>]*>(?:(?!</pre>).)*git switch --detach ([0-9a-f]+)',
                   text, re.S)
    if not sw:
        fail(f, "沒有切回本章快照的指令(git switch --detach <commit>)")
    elif not commit.startswith(sw.group(1)) and not sw.group(1).startswith(commit):
        fail(f, f"重現指令切到 {sw.group(1)},但頁面宣告的快照是 {commit}")


# -----------------------------------------------------------------------------
# check 13:圖例裡的執行者色,字義必須是那個執行者
#
# WHY: 同一個紫色,在 step1 代表 segment、在 step4 代表 objcopy、在 step5 代表
#      記憶體映射 I/O、在 step7 代表 CPU。讀者跨章看圖,顏色的意思一直在換,
#      「色彩 = 執行者」就失效了。資料分類請改用 --d1 / --d2 / --rsv 這類中性色。
# 規則:legend 項目用了 --cpu / --stub / --cee / --hw,文字就必須含該執行者的關鍵字。
# -----------------------------------------------------------------------------
EXECUTOR_WORDS = {"cpu": ("CPU", "BIOS"), "stub": ("組語",), "cee": ("C",),
                  "hw": ("硬體",)}


def check_legend_executors(f, text):
    if not step_no(f):
        return
    for m in re.finditer(r'<i style="background:var\(--(cpu|stub|cee|hw)\)"></i>([^<]*)', text):
        role, label = m.group(1), m.group(2)
        if not any(w in label for w in EXECUTOR_WORDS[role]):
            fail(f, f"~L{line_of(text, m.start())}: 圖例用了執行者色 --{role},"
                    f"但字義不是那個執行者", label.strip()[:40])


# -----------------------------------------------------------------------------
# check 14:<style> 的大括號要成對
#
# WHY: 刪掉「上一章特有、本章用不到」的 CSS 時,一條跨兩行的規則只刪了第一行,
#      第二行的 `…}` 留在原地——瀏覽器會吃掉後面一整段規則,版面悄悄壞掉,
#      而 HTML 結構檢查完全看不出來。
# -----------------------------------------------------------------------------
def check_style_braces(f, text):
    m = re.search(r"<style>(.*?)</style>", text, re.S)
    if not m:
        return
    css = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    depth = 0
    for i, ch in enumerate(css):
        depth += (ch == "{") - (ch == "}")
        if depth < 0:
            fail(f, "<style> 裡多出一個 }(多半是刪 CSS 規則時漏刪了續行)",
                 css[max(0, i - 60):i + 1].strip().split("\n")[-1][:72])
            return
    if depth:
        fail(f, f"<style> 裡少了 {depth} 個 }}")


CHECKS = [check_prompt_multiline, check_subsection_anchor, check_legend_executors,
          check_style_braces,
          check_bare_toolnames, check_datak_pairs,
          check_undefined_symbols, check_linker_contract,
          check_pre_provenance, check_term_has_no_cmd,
          check_page_width, check_step_chapter,
          check_verify_claims]


def main():
    show_info = "--list" in sys.argv
    files = sorted(glob.glob(os.path.join(DOCS, "*.html")))
    if not files:
        print(f"找不到 {DOCS}/*.html", file=sys.stderr)
        return 2

    for f in files:
        text = open(f, encoding="utf-8").read()
        for chk in CHECKS:
            chk(f, text)

    if fails:
        print(f"FAIL — {len(fails)} 項結構斷點\n")
        cur = None
        for fn, msg, quote in fails:
            if fn != cur:
                print(f"  {fn}")
                cur = fn
            print(f"    ✗ {msg}")
            if quote:
                print(f"      | {quote}")
        print()
    else:
        print(f"PASS — {len(files)} 個檔案,無結構斷點\n")

    if show_info and infos:
        print(f"INFO — {len(infos)} 處需人工實跑複核(機器判不出來):\n")
        cur = None
        for fn, msg, quote in infos:
            if fn != cur:
                print(f"  {fn}")
                cur = fn
            print(f"    ? {msg}")
            if quote:
                print(f"      | {quote}")
        print()
    elif infos:
        print(f"({len(infos)} 處需人工複核,用 --list 列出)\n")

    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
