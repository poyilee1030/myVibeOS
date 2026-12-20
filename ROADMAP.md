# myVibeOS 學習路線圖（ROADMAP）

> **最終目標**：在 QEMU 模擬器上跑一個能用鍵盤打字、有內建指令的互動式終端機作業系統。
>
> **目標平台**：x86 32-bit Protected Mode（最經典、文件最齊全的教學路線）。
>
> **工作方式**：**每一個 step = 一個 Pull Request**。從 Step 0 開始，一次只開一個 PR、完成一個 step、merge 後再進下一個。完成 PR #0–#12 即達成目標。

---

## 🔁 PR 工作流程（本 repo 的鐵則）

這個 repo 跟舊的 `vibeOS` 最大的差別：**不再直接 commit 到 `main`，每個 step 都走 PR**。

### 每個 step 的標準流程
1. **開分支**：`git switch -c step-NN-<short-name>`（例：`step-03-protected-mode`）
2. **實作 + 寫文件**：程式碼 + `docs/stepNN.html`（由 `docs/_build/` 產生的教學頁：原稿 `docs/_build/src/stepNN.body.html`、實跑指令 `docs/_build/runs/stepNN/`；章首檔案表與導讀卡 → 每節先跑一次再解釋 → 常見錯誤 → 小結；做法見 CLAUDE.md 的「文件」）
3. **本機驗證**（見下方）
4. **勾掉本檔對應的 checkbox**，一起進這個 PR
5. **開 PR**：標題 `Step NN: <做了什麼>`，內文附上 QEMU 驗證輸出
6. Review 後 **squash-merge** 進 `main`，刪分支，再開下一個

### PR「完成定義」（Definition of Done）
- [ ] `make` 能成功 build，無 error
- [ ] QEMU 開機並印出預期輸出（截圖或貼文字）
- [ ] 新增 `docs/stepNN.html`（在 `docs/_build/book.py` 加一筆、重建；`check.py` 與 `check_book.py` 全過）
- [ ] 勾掉 ROADMAP 對應項目
- [ ] PR 內文寫清楚「這步新增了什麼、怎麼驗證的、目前限制」

### Headless 驗證的正確姿勢
QEMU `-nographic` 在非互動 session 裡**不要 pipe 到 `head`**（會因 SIGPIPE 早退、看不到完整輸出）。用 timeout + 重導到檔案：

```bash
timeout 10 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic \
  -serial mon:stdio > /tmp/boot.log 2>&1; cat /tmp/boot.log
```

同一件事寫成了腳本：`scripts/qemu-check.sh tests/boot.expect` 無頭開機、把序列埠輸出寫檔，
逐行比對 `tests/boot.expect`（依序出現的子字串）；要模擬打字時加 `-k tests/boot.keys`
（一行一個 QEMU monitor 指令，例如 `sendkey shift-h`，`sleep 秒數` 由腳本自己等）。
GitHub Actions（`.github/workflows/boot.yml`）每個 PR 都跑一次 `make` + 這支腳本 + 教材的三支檢查器。
CI 和讀者一樣照 Step 0 從原始碼編 cross-compiler（binutils 2.45 + `scripts/build-gcc.sh` 的 gcc 15.2.0），編好的 `$HOME/opt/cross` 用 actions/cache 存起來，之後的 run 直接還原。`scripts/host-toolchain.sh` 的替身只留給編不了工具鏈的環境。

---

## 📏 份量評估與重整說明

我把舊 `vibeOS/ROADMAP.md` 的每個 step 依「新程式碼量 + 觀念密度 + 能否獨立開機驗證」評了等級。**結論：原本的 step 並非每個都一樣大**，做了一處重整：

| 本 repo PR | 內容 | 份量 | 對應舊 Step | 備註 |
|:---:|------|:---:|:---:|------|
| **#0** | 工具鏈（i686-elf cross-compiler）| M | 0 | 程式碼少，但要等編譯 + 寫建置文件 |
| **#1** | Real Mode Bootloader | M | 1 | |
| **#2** | `int 0x13` 載入 Stage 2 | M | 2 | |
| **#3** | A20 + GDT + 切 Protected Mode | **L** | 3 | 不可分割：PE 切換需 GDT，A20 太小不獨立成步 |
| **#4** | 設 stack、跳進 C kernel | M | 4 | |
| **#5** | VGA 文字模式驅動 | M | 5 | |
| **#6** | IDT + ISR 中斷框架 | **L** | 6 | 一次鋪 32 個例外 stub，不可分割 |
| **#7** | PIC remap + PIT 計時器 | M | **7 + 8** | ⭐**合併**：PIT 單獨太小，且它正是驗證 PIC remap 成功的第一個 IRQ |
| **#8** | PS/2 鍵盤驅動 | M–L | 9 | scancode 表偏大但機械化 |
| **#9** | 實體記憶體管理 PMM | M–L | 10 | ⚠️ E820 須在 real mode 抓（見該步備註）|
| **#10** | 分頁 Paging | **L** | 11 | 概念最難，不可分割 |
| **#11** | Heap / kmalloc | M | 12 | |
| **#12** | 互動式 Shell 🎯 | M–L | 13 | 目標達成 |

**重整重點：**
- **唯一的合併**：原 Step 7（PIC）+ Step 8（PIT）→ 本 repo PR #7。PIT 原本是全表唯一的「特小號」，而且功能上就是拿來驗證 PIC remap 有沒有成功，兩者天生綁定。
- **L 級的 #3 / #6 / #10**：天生較大，但拆開就會變成「無法獨立開機驗證的半成品」，違反 PR 鐵則。所以維持單一 PR，心理上要知道這三個 PR 會大一點、做久一點。
- 其餘都是 M 級，一 PR 一 step 剛剛好。

> 💡 PR #0–#2 的程式碼在舊 `vibeOS` repo 已經實作且 QEMU 驗證過，這幾個 PR 主要是「把既有 bootloader 以 PR 形式重新落地 + 補文件」，會比較快。真正從零寫起是從 PR #3 開始。

---

## 階段一：從開機到進入 C 的世界

- [x] **PR #0 — 工具鏈準備**　`M`
  - 安裝 `nasm`、依賴套件（`libgmp/mpfr/mpc/isl-dev`, `texinfo`）
  - **建立 cross-compiler `i686-elf-gcc`**（binutils 先、gcc 後；只 build `all-gcc` + `all-target-libgcc`）← 整個專案最重要的前置
  - 產出：建置腳本 `build-gcc.sh` + `docs/step00.html`
  - **常見錯誤**：用 host `gcc` 編 kernel（會連到 host libc，裸機必爆）；編 gcc 前 PATH 沒含剛裝的 binutils；漏掉 `all-target-libgcc`（日後 64-bit 運算連結失敗）。

- [x] **PR #1 — Real Mode Bootloader**　`M`
  - **三大觀念**：①BIOS 把 MBR 載到 `0x7C00` 並驗證 `0xAA55` 簽名　②Real Mode「區段:偏移」定址（段×16+偏移）　③BIOS 中斷服務（`int 0x10` 印字）
  - **常見錯誤**：沒初始化 `DS/ES/SS` 就讀資料；設 `SS:SP` 中間被中斷打斷（要先 `cli`）；忘記填到 510 bytes 導致簽名位置跑掉。
  - 產出：`boot/boot.S`、`boot/boot.ld`、`Makefile`、`docs/step01.html`

- [x] **PR #2 — Bootloader 從磁碟讀取 Stage 2（`int 0x13`）**　`M`
  > kernel 一定大於 512 bytes，bootloader 必須把它從磁碟讀進記憶體。
  - **三大觀念**：①`int 0x13` BIOS 磁碟讀取（AH=02h 讀、AH=00h 重置）　②CHS vs LBA 定址（讀第一條磁軌 C=0,H=0 不受磁碟幾何影響）　③開機磁碟號碼由 BIOS 放在 `DL`
  - **常見錯誤**：寫死磁碟號碼 `0x80`（應直接用 `DL`）；沒檢查 carry flag 與重試；把 kernel 載到會覆蓋 IVT/BDA 或 bootloader 自己的位址；一次讀取跨越 64KB 段邊界。
  - 產出：`boot/stage2.S`、`boot/stage2.ld`、更新 `boot.S`/`Makefile`、`docs/step02.html`

- [x] **PR #3 — 開 A20、切換到 Protected Mode**　`L`（較大，不可分割）
  - **三大觀念**：①GDT（null/code/data 三個 flat descriptor）　②A20 line（不開的話 1MB 以上位址會 wrap around）　③設 `CR0.PE` 後必須 **far jump** 才能 flush pipeline、真正換到 32-bit CS
  - **常見錯誤**：忘記 far jump（仍在跑舊的 16-bit CS）；GDT descriptor 的 base/limit/granularity/32-bit 位元擺錯；`lgdt` 給錯線性位址；切換後忘記重設 `ds/es/ss/fs/gs`。

- [x] **PR #4 — 設好 stack，跳進 C kernel**　`M`
  - **三大觀念**：①freestanding 環境（無 libc、無 crt0，需自備一切）　②linker script 把 kernel 放到固定位址（如 `0x100000`）　③組語與 C 的 calling convention（cdecl）銜接
  - **常見錯誤**：沒加 `-ffreestanding -nostdlib`；呼叫 C 前 stack 沒設好；假設 `.bss` 已被清零（要自己清）；entry point 沒對齊或忘了 Multiboot header。

---

## 階段二：基本輸出與輸入（終端機的雙腳）

- [x] **PR #5 — VGA 文字模式驅動**　`M`
  - **三大觀念**：①`0xB8000` 記憶體映射的文字緩衝區　②每格 2 bytes＝字元＋顏色屬性，80×25　③捲動（scrolling）與硬體游標
  - **常見錯誤**：offset 公式 `(y*80+x)*2` 算錯；忘記 attribute byte 變成黑字黑底看不到；寫超出邊界；沒用 CRTC port `0x3D4/0x3D5` 更新硬體游標。

- [x] **PR #6 — IDT 與中斷處理框架**　`L`（較大，不可分割）
  - **三大觀念**：①IDT 256 個 gate descriptor　②CPU 例外（exception）vs 硬體中斷　③ISR stub 要保存暫存器、用 `iret` 返回
  - **常見錯誤**：用 `ret` 而非 `iret`；某些例外會 push error code 造成 stack 對位不一致；ISR 沒保存/還原暫存器；`lidt` 位址錯。

- [x] **PR #7 — 重新映射 PIC + PIT 計時器（接上第一個硬體中斷）**　`M`　← 合併原 Step 7 + 8
  > PIC remap 後，用 PIT 的 IRQ0 當作「第一個真正會週期觸發的中斷」來驗證整條中斷鏈通了。
  - **三大觀念（PIC）**：①8259 PIC 主從架構　②把 IRQ remap 到 `0x20–0x2F`（避開 CPU 例外向量）　③EOI（End Of Interrupt）
  - **三大觀念（PIT）**：①PIT 8254 與 `1193182 Hz` 基頻分頻　②IRQ0 週期性 tick　③`divisor = 1193182 / 目標頻率`
  - **常見錯誤**：不 remap 導致 IRQ0 撞上 `0x08` double fault；忘記送 EOI 害之後中斷全死；IRQ 8–15 要對主＋從兩個 PIC 都送 EOI；IDT 還沒設好就 `sti`；divisor 算錯或 low/high byte 順序寫反；tick 計數器沒加 `volatile`。
  - 驗證點：螢幕上 tick 數會持續跳動 → 代表 PIC remap + EOI + PIT 全部正確。

- [x] **PR #8 — PS/2 鍵盤驅動（終端機的輸入）**　`M–L`
  - **三大觀念**：①port `0x60`（資料）/ `0x64`（狀態）　②scancode set 1 的 make/break code　③scancode→ASCII 對照表＋修飾鍵
  - **常見錯誤**：沒檢查 status 就讀 `0x60`；沒區分按下/放開（break code 的 `0x80` bit）造成重複輸入；沒處理 Shift/Caps；在中斷處理裡做太多事；忘記送 EOI。
  - **決策（PR #8）**：IRQ1 只把 raw scancode 放進 64 格 SPSC 環狀緩衝區，翻譯（Shift/Caps、查表）在主迴圈的 `keyboard_getchar()` 做——Step 12 shell 的事件模型提前在這裡定型。延伸鍵（0xE0 前綴）先略過。新增 `make run-curses`：`-nographic` 的按鍵進的是 COM1，不是 PS/2 鍵盤。
  - **驗收**：`tests/boot.keys` 用 QEMU monitor `sendkey` 打 `Hello, World!`，`tests/boot.expect` 比對回顯、scancode 統計（33 個：17 make、16 break）、前 16 個 scancode 與 PASS。

---

## 階段三：記憶體管理（讓系統長大）

- [x] **PR #9 — 實體記憶體管理（PMM）**　`M–L`
  - **三大觀念**：①用 `int 0x15, E820` 取得 BIOS 記憶體地圖　②page frame（4KB）　③bitmap 或 stack allocator
  - ⚠️ **架構伏筆**：E820 是 BIOS 服務，**只能在 real mode 用**。進 PR #3 的 Protected Mode 後就呼叫不到了。所以做這步時要**回頭在 Stage 2（切 PM 之前）呼叫 `int 0x15/E820`，把記憶體地圖存到固定位址**，再讓 32-bit kernel 來解析。等於這個 PR 會同時動到 real-mode 與 C 兩邊。
  - **常見錯誤**：忘了在 real mode 階段先抓 E820；把 kernel 自己佔的記憶體標成 free；沒對齊 4KB；把低位 0–1MB 當成可用。
  - **決策（PR #9）**：地圖存在實體位址 0x500（筆數）/ 0x508（每筆 24 bytes、最多 32 筆），`boot/stage2.S` 與 `kernel/e820.h` 各寫一份常數。配置器用 bitmap（一頁 1 bit），放在 `__kernel_end` 之後的 4 KB 邊界；初始化先全部填 1、再挖 usable（頭尾對齊）、再保留整個第一個 1 MB。只管 4 GB 以下。`STAGE2_SECTORS` / `KERNEL_SECTORS` 16 → 32；CFLAGS 加 `--param=min-pagesize=0`。
  - **驗收**：QEMU 128 MiB 回 7 筆（含一筆 4 GB 以上的保留區），空頁框 32480；第一頁 0x100000、還了再配拿回同一頁、重複釋放被拒、計數歸位。

- [x] **PR #10 — 分頁 Paging（虛擬記憶體）**　`L`（概念最難，不可分割）
  - **三大觀念**：①page directory / page table 兩層結構　②`CR3` 放 page directory 的實體位址、`CR0.PG` 開啟　③identity mapping 與 page fault（#PF）
  - **常見錯誤**：開 paging 前沒先 identity map 目前正在執行的程式碼（一開就 fault）；PTE 的 present/rw 位元錯；改了映射沒 `invlpg` flush TLB；page table 沒 4KB 對齊。
  - **決策（PR #10）**：page directory 與 page table 都從 PMM 拿、先清 0；一對一映射前 4 MB（一張 page table），kernel、堆疊、VGA、E820 地圖、bitmap 與頁表本身都在裡面，所以「實體位址當指標用」仍成立——`get_table` 拒絕放在 4 MB 以外的新 page table。`isr.c` 加 `isr_set_handler`：例外 handler 回 1 表示修好了，`isr_handler` 直接返回、重新執行出事的指令。#PF handler 讀 CR2 與 error code；只有 0xD0000000–0xDFFFFFFF 的「不存在」錯誤會當場配一頁、清 0、映射（需求分頁的示範），其他印出原因後停機。`map_page` / `unmap_page` 都 `invlpg`。配不到 4 MB 以內的頁時，開分頁之前印出原因停機。Step 9 的 PMM 自我測試保留當回歸。
  - **驗收**：PD 在 0x100000、第一張 PT 在 0x101000，CR3 = 0x100000、CR0.PG = 1 後照常印字；0xC0000000 映射到新頁框寫入、從實體位址讀回；同一頁框第二個虛擬位址讀到同一個值；解除映射後查不到；寫 0xD0000000 觸發 #PF、配到 0x104000 後重新執行成功。實驗：不做一對一映射 → #PF → #DF → triple fault；拿掉 `unmap_page` 的 `invlpg` → 解除後照樣讀到舊值。

- [x] **PR #11 — Heap 與 kmalloc**　`M`
  - **三大觀念**：①`kmalloc`/`kfree` 與 free list　②block header（metadata）　③對齊與碎片化
  - **常見錯誤**：回傳指標沒對齊；metadata 被使用者資料覆蓋；釋放時沒合併相鄰 free block 造成碎片；heap 成長時沒向 paging 要新頁。
  - **決策（PR #11）**：heap 在虛擬位址 0xE0000000，上限 4 MB（一張 page table）。每塊 16 bytes 標頭（magic 兼表示用掉/空著、size、prev、requested），大小湊成 16 的倍數，回傳指標對齊 16。所有區塊依位址串成 implicit list，first-fit，大太多就切；kfree 先走一遍確認是區塊開頭（拒絕重複釋放、指到中間、標頭被蓋掉），再和前後的空塊合併；跟著 size 走之前先檢查標頭（`block_ok`），串列斷了 kmalloc 就回 0。不夠時向 PMM 要頁、`map_page` 接在尾端；heap 的頁只透過虛擬位址用，頁框可以在 4 MB 以外。Step 9、10 的自我測試保留當回歸。
  - **驗收**：一開始 1 頁、1 個 4080 bytes 的空塊；kmalloc 10/100/32 → 0xe0000010/0xe0000030/0xe00000b0；還中間那塊再要 50 拿回同一位置；重複釋放與中間指標被拒絕；全部還回去合併成 1 塊 4080；kmalloc 10000 長到 3 頁、寫滿驗證；還回去 1 塊 12272；8 MB 回 0。

---

## 階段四：終端機（目標達成 🎯）

- [x] **PR #12 — 組裝成互動式 Shell / 終端機**　`M–L`
  - **三大觀念**：①主迴圈事件模型　②行緩衝與行編輯（含 backspace）　③指令解析 + 分派表（command table）
  - **常見錯誤**：在鍵盤中斷裡直接跑指令邏輯（正解：中斷只把鍵碼丟進 ring buffer，主迴圈再處理）；backspace 時緩衝與游標沒同步；字串解析 off-by-one；忘記 echo 使用者輸入。
  - **決策（PR #12）**：`kernel/shell.c` 的主迴圈讀 `keyboard_getchar`，行緩衝區 64 字元從 heap 拿（提示字元 8 個 + 64 < 80 欄，Backspace 不跨列）；Backspace 印 `"\b \b"`、空緩衝區不退；控制字元與滿了之後的字元不收也不印。Enter 時就地切成最多 8 個參數（連續空白只算一個分隔；太多就整行不執行），查 `commands[]`（名字、說明、函式）。指令：help、echo、clear、uptime、mem、reboot（8042 的 0xFE）。`PIT_HZ` 搬到 `pit.h`。Stage 2 32 → 48 個磁區（payload 17824 bytes）。CI 的按鍵測試 timeout 12 → 25 秒。
  - **驗收**：開機自我測試照跑之後出現 `vibeOS> `；help 列出六個指令；`echo hello   world` 印 `hello world`；打 `echo abcx`、Backspace、`d` 印 `abcd`；uptime 印 tick 數；mem 印 32470 個空頁框、heap 3 頁 2 塊 12176 bytes；不存在的指令印 unknown command；9 個參數印 too many arguments。

---

## 待辦：做某一步時發現、但不屬於那一步的缺陷

- [x] **spurious IRQ7 / IRQ15**（PR #8 時記下）：`irq.c` 對每個 IRQ 都送 non-specific EOI。真硬體上 IRQ7/15 可能是雜訊造成的假中斷，要先讀 PIC 的 ISR（OCW3 0x0B）確認，假的就不送（IRQ15 只送主 PIC）。QEMU 不會產生，所以排在之後；開更多 IRQ 線（滑鼠、硬碟）之前要做。
  - **修正**：`pic_read_isr()` 用 OCW3 0x0B 讀兩顆 PIC 的 ISR；`irq_handler` 遇到 IRQ7 / IRQ15 先查 ISR，那一位是 0 就記一次 spurious、不呼叫 handler：IRQ7 什麼都不送，IRQ15 只對主 PIC 的 IRQ2 送 specific EOI（0x62）。**驗收**：開機自我測試在 IRQ0 的 handler 裡打 `int 0x27` / `int 0x2f`，主 PIC 的 ISR 維持 0x01（修正前被多送的 EOI 清成 0x00）、從 PIC 0x00、兩條線各計 1 次。

- [x] **PMM 的 bitmap 放不下時改放 1 MB 以上**（PR #9 自審記下）：bitmap 固定放在 `__kernel_end` 之後、要在 0x80000（堆疊）以下。4 GB 的機器要 128 KB；kernel 長到 `__kernel_end` 超過約 0x60000 時會 PANIC。到時候改成放在第一塊夠大的 1 MB 以上 usable 區，並把它佔的頁標成用掉。
  - **修正**：`PMM_LOW_LIMIT`（預設 0x80000，可用 `-D` 覆寫）以下放不下時，從 1 MB 起找第一段連續 n 頁都能配、而且在一對一映射的 4 MB 以內的頁框放 bitmap；`frame_allocatable` 把那幾頁當成不能配（初始化時不會清成 0、還頁時被拒絕）。都找不到才 PANIC。Makefile 加 `EXTRA_CFLAGS`。**驗收**：`make EXTRA_CFLAGS=-DPMM_LOW_LIMIT=0x8000` 的映像比對 `tests/pmm-high.expect`（CI 在正常開機測試之後跑）：bitmap 4092 bytes 在 0x100000、保留 1 頁、空頁框 32479、第一個配出去的是 0x101000，分頁與 heap 的自我測試照過。修正前印 `pmm: PANIC: bitmap would overlap the stack`。手動用 `-m 3584` 跑：bitmap 98300 bytes、保留 24 頁。

- [x] **鍵盤緩衝區滿時丟掉修飾鍵的放開碼**（PR #8 自審記下）：IRQ1 在 64 格滿了時丟掉新的 byte，若丟的是 Shift 的 break（0xAA），之後的字母一直是大寫，直到再按一次 Shift；丟的是 0xE0 之後那個 byte，`extended` 會吃掉下一個鍵。主迴圈每個中斷都會清空緩衝區，QEMU 裡測不到；Step 12 的 shell 若有長時間不讀鍵盤的指令，要在偵測到 dropped 增加時重設修飾鍵狀態。
  - **修正**：IRQ1 丟 byte 時記下當時的 head（`gap_at`）；主迴圈的 `keyboard_getchar` 讀到那個位置時（關中斷讀這兩個變數），把左右 Shift、Caps Lock 按著與否、`extended` 歸零（Caps Lock 的開關不動）。之後連續丟好幾次時只記最後一個斷點。shell 加 `sleep N`（N 秒只等計時器、不讀鍵盤，醒來印出丟了幾個 scancode），當驗收工具；CI 的按鍵測試 timeout 25 → 40 秒。**驗收**：`sleep 5` 期間打 30 個 a 再按 Shift+a：Enter 的放開碼 + 60 + 2a 1e 9e 剛好 64，Shift 的放開碼被丟、印 `1 scancode dropped`；下一行打 `echo ok` 印 `ok`（修正前變成 `ECHO OK`、unknown command）。

## 階段五（選修，做完還想深入）

- [ ] **PR #13 — 檔案系統**（先做 RAM disk / 簡易 FAT）
- [ ] **PR #14 — 多工與排程**（context switch、PCB、round-robin）
- [ ] **PR #15 — System call 介面**（讓使用者程式透過 `int 0x80` 呼叫 kernel）

---

> 參考資料：OSDev Wiki、JamesM's Kernel Tutorial、Bran's Kernel Development
