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
CONT_END = re.compile(r"(\\|\bdo\b|\bthen\b|\{|;)\s*$")


def check_prompt_multiline(f, text):
    for m in re.finditer(r"<pre[^>]*>(.*?)</pre>", text, re.S):
        block = strip_tags(m.group(1))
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
    h3_ids = set(re.findall(r"<h3[^>]*\bid=\"([^\"]+)\"", text))
    for m in re.finditer(r'href="#([A-Za-z0-9_-]+)"[^>]*>\s*§(\d+)-(\d+)', text):
        target, sec, sub = m.group(1), m.group(2), m.group(3)
        if target not in h3_ids:
            fail(f, f"~L{line_of(text, m.start())}: §{sec}-{sub} 連到 #{target},"
                    f"但沒有對應的 <h3 id>,會落在父節開頭",
                 f'href="#{target}">§{sec}-{sub}')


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
JUMP_REF = re.compile(
    r"\b(?:call|jmp|jz|jnz|je|jne|jc|jnc|ja|jae|jb|jbe|jg|jl|loop)\s+"
    r"([A-Za-z_][A-Za-z0-9_]*)\b")
IMM_REF = re.compile(r"\$([A-Za-z_][A-Za-z0-9_]*)\b")
MEM_REF = re.compile(r"\bmov[bwl]\s+(?:%\w+,\s*([a-z_][a-z0-9_]*)|"
                     r"([a-z_][a-z0-9_]*),\s*%\w+)")
ONEOP_REF = re.compile(r"\b(?:dec|inc|neg|not|mul|div|push|pop)[bwl]?\s+"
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
    refs = {r for r in refs if not r[0].isdigit() and len(r) > 2}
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

    labels = set(LABEL_DEF.findall(alls))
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




# -----------------------------------------------------------------------------
# check 8:叫讀者 make,卻沒說 repo 的程式碼已經走到後面的 step
#
# WHY: 每一章的預期輸出都是「那一章當時」的。repo 一路做到 Step 7 之後,
#      直接 make 得到的是最新版——磁區數變了、banner 變了、demo 內容也變了。
#      章節裡補上「先 make」很自然,但少了那句免責,讀者照做只會對不上。
#      真實案例:step2 §8-1 的 512/1024/1536 全錯(現在是 8192/8704);
#      step5、step6 期望的 banner 在 HEAD 都印不出來(HEAD 是 Step 7 的 demo)。
#      同一個病在三份文件上重複,所以升級成檢查。
# 規則:非最後一章的頁面,若出現「make」指令,就必須在附近有一句說明
#      (提到「已經走到 / 當時 / 已前進 / 已是 Step」之類的字樣)。
# -----------------------------------------------------------------------------
LAST_STEP = 7          # ROADMAP 目前完成到 Step 7;之後往前推進時記得改
# 只認「行首(可帶 $ 提示符)的 make」——否則 `for c in gcc g++ make bison`
# 這種「檢查工具是否存在」的清單也會被當成 make 指令而誤報。
MAKE_CMD = re.compile(r"^\s*(?:\$\s*)?make(?:\s+\w+)?\s*(?:#.*)?$", re.M)
DIVERGED_HINT = re.compile(r"已經走到|已前進|當時的值|當時<u>|Step \d+ <u>當時|"
                           r"repo 現在的|已經是 Step|不是本章")


def check_stale_make(f, text):
    m = re.search(r"step(\d+)-detail\.html$", os.path.basename(f))
    if not m or int(m.group(1)) >= LAST_STEP:
        return                      # 最後一章的 make 本來就對得上
    for blk in re.finditer(r"<pre[^>]*>(.*?)</pre>", text, re.S):
        body = strip_tags(blk.group(1))
        if not MAKE_CMD.search(body):
            continue
        # 往前後各看 1500 字,找有沒有「repo 已分歧」的說明
        s, e = max(0, blk.start() - 1500), min(len(text), blk.end() + 1500)
        ctx = strip_tags(text[s:e])
        # 只管「建這個 OS 映像」的 make。step0 的 `make -j$(nproc)` 是在編
        # binutils/gcc,與 repo 的 build/ 無關,不該被這條規則管到。
        if "build/" not in ctx:
            continue
        if not DIVERGED_HINT.search(ctx):
            fail(f, f"~L{line_of(text, blk.start())}: 叫讀者 make,但沒說 repo 的程式碼"
                    f"已經走到 Step {LAST_STEP}——照做會對不上本章的預期輸出",
                 next((l.strip() for l in body.split("\n")
                       if re.match(r"\s*(?:\$\s*)?make\b", l)), "")[:60])
            return                  # 一頁報一次就夠


CHECKS = [check_prompt_multiline, check_subsection_anchor,
          check_bare_toolnames, check_datak_pairs,
          check_undefined_symbols, check_linker_contract,
          check_stale_make,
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
