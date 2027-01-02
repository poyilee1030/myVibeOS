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
PHASE3 = "階段三 · 記憶體管理"
PHASE4 = "階段四 · 終端機"
PHASE5 = "階段五 · 多工、user mode、檔案系統（選修）"
PHASE6 = "階段六 · shell 進 ring 3、檔案寫回硬碟（選修）"
PHASE7 = "階段七 · 行程之間怎麼合作（選修）"
PHASE8 = "階段八 · 網路，從網卡到 ping（選修）"
PHASE9 = "階段九 · 虛擬記憶體進階（選修）"
PHASE10 = "階段十 · 檔案系統進階（選修）"
PHASE11 = "階段十一 · 多核心（選修）"
PHASE12 = "階段十二 · TCP，用瀏覽器打開 myVibeOS 的網頁（選修）"
PHASE13 = "階段十三 · 執行緒（選修）"
PHASE14 = "階段十四 · 圖形畫面（選修）"
PHASE15 = "階段十五 · 在系統裡寫程式（選修）"

# 實跑輸出用的工具鏈。全部用 Step 0 從原始碼編的 cross-compiler（Step 8–12 起初用替身寫成，
# 2026-12-20 在 CI 用真工具鏈重跑、換掉了輸出）。TOOLS_SHIM 留給以後在替身環境寫、還沒重跑的章。
TOOLS_CROSS = "QEMU 8.2.2、i686-elf-gcc 15.2.0、GNU binutils 2.45"
TOOLS_SHIM = ("QEMU 8.2.2、替身工具鏈：系統 gcc 13.3.0 與 binutils 2.42 包成 i686-elf-*"
              "（<code>scripts/host-toolchain.sh</code>）")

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
    dict(key="step08", file="step08.html", num="8", badge="STEP 08", phase=PHASE2,
         label="Step 8", short="PS/2 鍵盤",
         title="PS/2 鍵盤：IRQ1、scancode 與環狀緩衝區", rev="5610584"),
    dict(key="step09", file="step09.html", num="9", badge="STEP 09", phase=PHASE3,
         label="Step 9", short="E820 與 PMM",
         title="E820 記憶體地圖與實體記憶體管理（PMM）", rev="af1e44d"),
    dict(key="step10", file="step10.html", num="10", badge="STEP 10", phase=PHASE3,
         label="Step 10", short="分頁 Paging",
         title="分頁：兩層頁表、一對一映射與 page fault", rev="e4cfd88"),
    dict(key="step11", file="step11.html", num="11", badge="STEP 11", phase=PHASE3,
         label="Step 11", short="Heap 與 kmalloc",
         title="Heap：kmalloc、區塊標頭與碎片", rev="073909c"),
    dict(key="step12", file="step12.html", num="12", badge="STEP 12", phase=PHASE4,
         label="Step 12", short="互動式 Shell",
         title="互動式 shell：行編輯、指令解析與指令表", rev="9ee6b97"),
    dict(key="step13", file="step13.html", num="13", badge="STEP 13", phase=PHASE5,
         label="Step 13", short="多工與排程",
         title="多工：PCB、context switch 與 round-robin 排程", rev="ad2ebd7", tools=TOOLS_SHIM),
    dict(key="step14", file="step14.html", num="14", badge="STEP 14", phase=PHASE5,
         label="Step 14", short="User mode 與 TSS",
         title="User mode：特權等級、TSS 與第一個 ring 3 程式", rev="16e09c3", tools=TOOLS_SHIM),
    dict(key="step15", file="step15.html", num="15", badge="STEP 15", phase=PHASE5,
         label="Step 15", short="System call",
         title="System call：int 0x80、呼叫慣例與不信任使用者的指標", rev="60cbf26", tools=TOOLS_SHIM),
    dict(key="step16", file="step16.html", num="16", badge="STEP 16", phase=PHASE5,
         label="Step 16", short="RAM disk 與 FAT12",
         title="檔案系統：LBA 載入、RAM disk 與唯讀的 FAT12", rev="8ff0cd4", tools=TOOLS_SHIM),
    dict(key="step17", file="step17.html", num="17", badge="STEP 17", phase=PHASE5,
         label="Step 17", short="載入 ELF",
         title="載入 ELF：program header 與每個行程自己的位址空間", rev="931c0c8", tools=TOOLS_SHIM),
    dict(key="step18", file="step18.html", num="18", badge="STEP 18", phase=PHASE6,
         label="Step 18", short="CR0.WP 與 copy_from_user",
         title="Kernel 遵守頁的權限：CR0.WP 與 copy_from_user / copy_to_user", rev="e10ec0e", tools=TOOLS_SHIM),
    dict(key="step19", file="step19.html", num="19", badge="STEP 19", phase=PHASE6,
         label="Step 19", short="open、read、close",
         title="檔案的 system call：open、read、close 與每個行程的 fd 表", rev="feb17c0", tools=TOOLS_SHIM),
    dict(key="step20", file="step20.html", num="20", badge="STEP 20", phase=PHASE6,
         label="Step 20", short="spawn、wait、讀鍵盤",
         title="行程的 system call：spawn、wait、孤兒與從鍵盤讀", rev="792329a", tools=TOOLS_SHIM),
    dict(key="step21", file="step21.html", num="21", badge="STEP 21", phase=PHASE6,
         label="Step 21", short="shell 進 ring 3",
         title="Shell 搬到 ring 3：init、system call 是唯一的門", rev="0fde07f", tools=TOOLS_SHIM),
    dict(key="step22", file="step22.html", num="22", badge="STEP 22", phase=PHASE6,
         label="Step 22", short="ATA 硬碟驅動",
         title="ATA PIO 硬碟驅動：用 I/O port 讀寫磁區", rev="5f6fd9b", tools=TOOLS_SHIM),
    dict(key="step23", file="step23.html", num="23", badge="STEP 23", phase=PHASE6,
         label="Step 23", short="可寫入的 FAT12",
         title="可寫入的 FAT12：建檔、寫入、刪檔，重開機之後還在", rev="9bda72a", tools=TOOLS_SHIM),
    dict(key="step24", file="step24.html", num="24", badge="STEP 24", phase=PHASE7,
         label="Step 24", short="argv 與使用者 heap",
         title="程式參數與使用者 heap：argv、sbrk 與 ring 3 的 malloc", rev="a864165", tools=TOOLS_SHIM),
    dict(key="step25", file="step25.html", num="25", badge="STEP 25", phase=PHASE7,
         label="Step 25", short="阻塞與喚醒",
         title="阻塞與喚醒：wait queue、sleep、mutex 與 semaphore", rev="0bceea9", tools=TOOLS_SHIM),
    dict(key="step26", file="step26.html", num="26", badge="STEP 26", phase=PHASE7,
         label="Step 26", short="fork、exec 與 COW",
         title="fork、exec 與 copy-on-write：一個行程變成兩個", rev="5f93990", tools=TOOLS_SHIM),
    dict(key="step27", file="step27.html", num="27", badge="STEP 27", phase=PHASE7,
         label="Step 27", short="pipe 與重導向",
         title="pipe 與重導向：shell 的 | 和 >", rev="83afb12", tools=TOOLS_SHIM),
    dict(key="step28", file="step28.html", num="28", badge="STEP 28", phase=PHASE7,
         label="Step 28", short="signal 與 Ctrl+C",
         title="signal 與 Ctrl+C：停掉一個不理你的程式", rev="1b8ed80", tools=TOOLS_SHIM),
    dict(key="step29", file="step29.html", num="29", badge="STEP 29", phase=PHASE8,
         label="Step 29", short="PCI 掃描",
         title="PCI 掃描：讓 kernel 自己找到網卡", rev="105310c", tools=TOOLS_SHIM),
    dict(key="step30", file="step30.html", num="30", badge="STEP 30", phase=PHASE8,
         label="Step 30", short="e1000 網卡驅動",
         title="e1000 網卡驅動：讓網卡自己搬封包", rev="ae20750", tools=TOOLS_SHIM),
    dict(key="step31", file="step31.html", num="31", badge="STEP 31", phase=PHASE8,
         label="Step 31", short="Ethernet 與 ARP",
         title="Ethernet 與 ARP：用 IP 位址問出 MAC 位址", rev="815e559", tools=TOOLS_SHIM),
    dict(key="step32", file="step32.html", num="32", badge="STEP 32", phase=PHASE8,
         label="Step 32", short="IP、ICMP 與 ping",
         title="IP 與 ICMP：在 shell 裡打 ping", rev="b5f35a4", tools=TOOLS_SHIM),
    dict(key="step33", file="step33.html", num="33", badge="STEP 33", phase=PHASE8,
         label="Step 33", short="UDP 與 DNS",
         title="UDP 與 DNS：把名字變成位址", rev="49fc051", tools=TOOLS_SHIM),
    dict(key="step34", file="step34.html", num="34", badge="STEP 34", phase=PHASE9,
         label="Step 34", short="用到才配頁",
         title="用到才配頁：VMA、會長的堆疊與不多答應", rev="44be935", tools=TOOLS_SHIM),
    dict(key="step35", file="step35.html", num="35", badge="STEP 35", phase=PHASE9,
         label="Step 35", short="mmap",
         title="mmap：把檔案當記憶體，也共用記憶體", rev="36c0cba", tools=TOOLS_SHIM),
    dict(key="step36", file="step36.html", num="36", badge="STEP 36", phase=PHASE9,
         label="Step 36", short="swap",
         title="swap：頁框不夠時，把頁搬到硬碟", rev="7be3350", tools=TOOLS_SHIM),
    dict(key="step37", file="step37.html", num="37", badge="STEP 37", phase=PHASE10,
         label="Step 37", short="接在檔尾寫",
         title="接在檔尾寫：lseek、O_APPEND 與 >>", rev="15ad5cc", tools=TOOLS_SHIM),
    dict(key="step38", file="step38.html", num="38", badge="STEP 38", phase=PHASE10,
         label="Step 38", short="子目錄",
         title="子目錄與路徑：mkdir、cd 與 ..", rev="62ca8e0", tools=TOOLS_SHIM),
    dict(key="step39", file="step39.html", num="39", badge="STEP 39", phase=PHASE10,
         label="Step 39", short="日誌",
         title="日誌：寫到一半斷電也不壞", rev="b374377", tools=TOOLS_SHIM),
    dict(key="step40", file="step40.html", num="40", badge="STEP 40", phase=PHASE11,
         label="Step 40", short="第二顆 CPU",
         title="叫醒第二顆 CPU", rev="ccfe23d", tools=TOOLS_SHIM),
    dict(key="step41", file="step41.html", num="41", badge="STEP 41", phase=PHASE11,
         label="Step 41", short="大鎖",
         title="spinlock 與一把大鎖", rev="dc79111", tools=TOOLS_SHIM),
    dict(key="step42", file="step42.html", num="42", badge="STEP 42", phase=PHASE11,
         label="Step 42", short="一起跑",
         title="兩顆 CPU 一起跑行程", rev="2ec2c13", tools=TOOLS_SHIM),
    dict(key="step43", file="step43.html", num="43", badge="STEP 43", phase=PHASE11,
         label="Step 43", short="拆開大鎖",
         title="拆開大鎖", rev="1131b3f", tools=TOOLS_SHIM),
    dict(key="step44", file="step44.html", num="44", badge="STEP 44", phase=PHASE12,
         label="Step 44", short="TCP 連線",
         title="TCP：建立與結束一條連線", rev="e2f43f0", tools=TOOLS_SHIM),
    dict(key="step45", file="step45.html", num="45", badge="STEP 45", phase=PHASE12,
         label="Step 45", short="收送資料",
         title="TCP：收送資料", rev="e4cd753", tools=TOOLS_SHIM),
    dict(key="step46", file="step46.html", num="46", badge="STEP 46", phase=PHASE12,
         label="Step 46", short="重送",
         title="TCP：掉封包也不壞", rev="b2e2af2", tools=TOOLS_SHIM),
    dict(key="step47", file="step47.html", num="47", badge="STEP 47", phase=PHASE12,
         label="Step 47", short="抓網頁",
         title="在 shell 抓一個網頁", rev="f740a01", tools=TOOLS_SHIM),
    dict(key="step48", file="step48.html", num="48", badge="STEP 48", phase=PHASE12,
         label="Step 48", short="網頁伺服器",
         title="讓瀏覽器打開 myVibeOS 的網頁", rev="2219ab1", tools=TOOLS_SHIM),
    dict(key="step49", file="step49.html", num="49", badge="STEP 49", phase=PHASE13,
         label="Step 49", short="執行緒",
         title="一個行程，兩條執行緒", rev="a4f94e5", tools=TOOLS_SHIM),
    dict(key="step50", file="step50.html", num="50", badge="STEP 50", phase=PHASE13,
         label="Step 50", short="兩條同時跑",
         title="同一個行程在兩顆 CPU 上一起跑", rev="bbf522a", tools=TOOLS_SHIM),
    dict(key="step51", file="step51.html", num="51", badge="STEP 51", phase=PHASE13,
         label="Step 51", short="futex 與鎖",
         title="futex、鎖與條件變數", rev="363cee4", tools=TOOLS_SHIM),
    dict(key="step52", file="step52.html", num="52", badge="STEP 52", phase=PHASE14,
         label="Step 52", short="圖形模式",
         title="點亮像素：圖形模式與 framebuffer", rev="96a62c7", tools=TOOLS_SHIM),
    dict(key="step53", file="step53.html", num="53", badge="STEP 53", phase=PHASE14,
         label="Step 53", short="滑鼠與事件",
         title="滑鼠，與按下、放開都看得到的按鍵", rev="d2102a4", tools=TOOLS_SHIM),
    dict(key="step54", file="step54.html", num="54", badge="STEP 54", phase=PHASE14,
         label="Step 54", short="疊起來的視窗",
         title="疊起來的視窗：合成與重畫", rev="7a7da0a", tools=TOOLS_SHIM),
    dict(key="step55", file="step55.html", num="55", badge="STEP 55", phase=PHASE14,
         label="Step 55", short="別的程式的視窗",
         title="別的程式也能開視窗：shm 與 poll", rev="fd3b7c7", tools=TOOLS_SHIM),
    dict(key="step56", file="step56.html", num="56", badge="STEP 56", phase=PHASE14,
         label="Step 56", short="視窗裡的 shell",
         title="視窗裡的 shell：pty 與終端機", rev="a8b59aa", tools=TOOLS_SHIM),
    dict(key="step57", file="step57.html", num="57", badge="STEP 57", phase=PHASE15,
         label="Step 57", short="文字編輯器",
         title="文字編輯器：控制碼、方向鍵與存檔", rev="6d886d2", tools=TOOLS_SHIM),
    dict(key="step58", file="step58.html", num="58", badge="STEP 58", phase=PHASE15,
         label="Step 58", short="編譯器的骨架",
         title="編譯器的骨架：從原始碼到 ELF", rev="0a76c9c", tools=TOOLS_SHIM),
    dict(key="step59", file="step59.html", num="59", badge="STEP 59", phase=PHASE15,
         label="Step 59", short="夠用的編譯器",
         title="夠用的編譯器：在 myVibeOS 裡寫、編、跑", rev="0ea93a8", tools=TOOLS_SHIM),
]

# 還沒寫的章（ROADMAP 上還沒做的 step）：目錄頁列出來，最後一章的「後章」也指向第一筆
PLANNED = [
]

BY_KEY = {c["key"]: c for c in CHAPTERS}


def prev_next(key):
    keys = [c["key"] for c in CHAPTERS]
    i = keys.index(key)
    prev = CHAPTERS[i - 1] if i > 0 else None
    nxt = CHAPTERS[i + 1] if i + 1 < len(CHAPTERS) else None
    return prev, nxt
