"""全書的章節清單：build.py、check.py、run.py 共用。

每一章釘在一個 commit（rev）：節錄用 `git show <rev>:<path>` 取行，
run.py 也在那個 commit 的 worktree 裡實跑。章停在當時，之後不跟著 main 改。
"""
from pathlib import Path

BUILD = Path(__file__).resolve().parent          # docs/_build
DOCS = BUILD.parent                               # docs
REPO = DOCS.parent                                # repo 根目錄
SRC = BUILD / "src"
RUNS = BUILD / "runs"

PHASE1 = "階段一 · 從開機到進入 C 的世界"
PHASE2 = "階段二 · 基本輸出與輸入"

# key：原稿檔名（src/<key>.body.html）與 runs/<key>/ 目錄名
# num：節號、圖號的前綴（A.1、圖 A.1；1.1、圖 1.1）
# label：別章引用這章時的稱呼
CHAPTERS = [
    dict(key="pa", file="pa.html", num="A", badge="預備 A", phase="預備知識",
         label="預備 A", short="讀懂 x86 組語",
         title="讀懂 x86 組語：AT&T 語法、暫存器與段:偏移定址", rev="a12b06b"),
    dict(key="step00", file="step00.html", num="0", badge="STEP 00", phase=PHASE1,
         label="Step 0", short="i686-elf cross-compiler",
         title="自己編一套 i686-elf cross-compiler", rev="2ccc31d"),
    dict(key="step01", file="step01.html", num="1", badge="STEP 01", phase=PHASE1,
         label="Step 1", short="Real Mode MBR",
         title="Real Mode 的第一個 512 bytes：MBR bootloader", rev="a12b06b"),
    dict(key="step02", file="step02.html", num="2", badge="STEP 02", phase=PHASE1,
         label="Step 2", short="int 0x13 載入 Stage 2",
         title="用 int 0x13 從磁碟載入 Stage 2", rev="cc48004"),
    dict(key="step03", file="step03.html", num="3", badge="STEP 03", phase=PHASE1,
         label="Step 3", short="A20、GDT、Protected Mode",
         title="開 A20、建 GDT，切進 32-bit Protected Mode", rev="b07b008"),
    dict(key="step04", file="step04.html", num="4", badge="STEP 04", phase=PHASE1,
         label="Step 4", short="跳進 C kernel",
         title="設好堆疊與 .bss，跳進 C 的 kernel_main", rev="8400964"),
    dict(key="step05", file="step05.html", num="5", badge="STEP 05", phase=PHASE2,
         label="Step 5", short="VGA 文字模式",
         title="VGA 文字模式驅動與 COM1 鏡像", rev="c49dd25"),
    dict(key="step06", file="step06.html", num="6", badge="STEP 06", phase=PHASE2,
         label="Step 6", short="IDT 與例外",
         title="IDT 與 32 個 CPU 例外的中斷框架", rev="338e072"),
    dict(key="step07", file="step07.html", num="7", badge="STEP 07", phase=PHASE2,
         label="Step 7", short="PIC 與 PIT",
         title="PIC remap 與 PIT 計時器：第一個硬體中斷", rev="a1a3f28"),
]

BY_KEY = {c["key"]: c for c in CHAPTERS}


def prev_next(key):
    keys = [c["key"] for c in CHAPTERS]
    i = keys.index(key)
    prev = CHAPTERS[i - 1] if i > 0 else None
    nxt = CHAPTERS[i + 1] if i + 1 < len(CHAPTERS) else None
    return prev, nxt
