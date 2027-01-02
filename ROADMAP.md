# myVibeOS 學習路線圖（ROADMAP）

> **最終目標**：在 QEMU 模擬器上跑一個能用鍵盤打字、有內建指令的互動式終端機作業系統。
>
> **目標平台**：x86 32-bit Protected Mode（最經典、文件最齊全的教學路線）。
>
> **工作方式**：**每一個 step = 一個 Pull Request**。從 Step 0 開始，一次只開一個 PR、完成一個 step、merge 後再進下一個。完成 PR #0–#12 即達成目標；階段五的 PR #13–#17 是選修的延伸（多工、user mode、system call、檔案系統、ELF）；階段六的 PR #18–#23 也是選修：讓 shell 本身變成 ring 3 的使用者程式、檔案能寫回硬碟；階段七的 PR #24–#28 一樣是選修：行程之間怎麼合作，做到 shell 能跑 `cat notes.txt | wc`。階段八的 PR #29–#33（網路，做到 shell 能打 `ping`）與階段九的 PR #34–#36（虛擬記憶體進階）也是選修，已經完成。接著，階段十的 PR #37–#39（檔案系統進階）2026-12-30 做完，階段十一的 PR #40–#43（多核心）2026-12-31 做完。階段十二的 PR #44–#48（TCP，做到主機的瀏覽器打得開 myVibeOS 送出的網頁）2027-01-01 開工，隔天做完。階段十三的 PR #49–#51（執行緒）2027-01-02 做完。階段十四的 PR #52–#56（圖形畫面、滑鼠與視窗）同一天做完。階段十五的 PR #57–#59（在系統裡寫程式：編輯器與小編譯器）2027-01-03 開工。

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
| **#13** | 多工與排程 | **L** | 階段五 | 階段五（選修）從這裡起，順序在 2026-12-20 重排 |
| **#14** | User mode（ring 3、TSS）| M–L | 階段五 | 原本沒有這一步：system call 的前提，獨立成步 |
| **#15** | System call（`int 0x80`）| M | 階段五 | |
| **#16** | RAM disk + 簡易 FAT 檔案系統 | **L** | 階段五 | |
| **#17** | 載入 ELF、每個程式自己的位址空間 | **L** | 階段五 | 把 #13–#16 串起來；2026-12-20 階段五全部完成 |
| **#18** | Kernel 遵守頁的權限（CR0.WP、copy_from_user）| M | 階段六 | 階段六（選修）從這裡起，2026-12-20 排定 |
| **#19** | 檔案的 system call（open、read、close）| M–L | 階段六 | 每個行程自己的 fd 表 |
| **#20** | 行程的 system call（spawn、wait）與讀鍵盤 | M–L | 階段六 | 阻塞的 system call |
| **#21** | Shell 搬到 ring 3 | M–L | 階段六 | 把 #18–#20 串起來；kernel 不再有 shell |
| **#22** | ATA PIO 硬碟驅動 | **L** | 階段六 | 使用者 2026-12-20 要求加入：寫入才能留到重開機之後 |
| **#23** | 可寫入的 FAT12（write、建檔、刪檔）| **L** | 階段六 | echo 寫檔、rm；重開機之後檔案還在 |
| **#24** | 程式參數（argv）與使用者 heap | M–L | 階段七 | 階段七（選修）從這裡起，2026-12-22 排定 |
| **#25** | 阻塞與喚醒（wait queue、mutex、semaphore）| M–L | 階段七 | 等待不再空轉；#27、#28 的前提 |
| **#26** | fork、exec 與 copy-on-write | **L** | 階段七 | 建在 #18 的 CR0.WP 上 |
| **#27** | pipe 與重導向（`\|`、`>`）| M–L | 階段七 | 把 #24–#26 串起來：`cat notes.txt \| wc` |
| **#28** | signal 與 Ctrl+C | **L** | 階段七 | 停得住卡住的程式；加 kill |
| **#29** | PCI 掃描：找到網卡 | M | 階段八 | 階段八（選修）從這裡起；階段八到十一都在 2026-12-30 排定 |
| **#30** | e1000 網卡驅動（DMA、中斷）| **L** | 階段八 | 收和送要一起做才驗證得了 |
| **#31** | Ethernet 與 ARP | M–L | 階段八 | 順便補上「睡著但有期限」，#32、#33 都要用 |
| **#32** | IP、ICMP 與 ping 🎯 | **L** | 階段八 | 階段八的目標；socket 從這裡開始 |
| **#33** | UDP 與 DNS | M–L | 階段八 | ring 3 的程式查得到名字 |
| **#34** | 需求分頁：用到才配頁 | M–L | 階段九 | 建在 #26 的 #PF 處理上；不靠階段八 |
| **#35** | mmap：檔案當記憶體、行程共用記憶體 | **L** | 階段九 | 載入程式也改用它 |
| **#36** | swap：頁框不夠時搬到硬碟 | **L** | 階段九 | |
| **#37** | 接在檔尾寫（lseek、`>>`）| M | 階段十 | 不靠階段八、九 |
| **#38** | 子目錄與路徑 | **L** | 階段十 | |
| **#39** | 日誌：寫到一半斷電也不壞 | **L** | 階段十 | 要包住 #37、#38 的每一種寫法，所以放最後 |
| **#40** | 叫醒第二顆 CPU | **L** | 階段十一 | 多核心排最後：每一處共用的資料都要重看，只想看一次 |
| **#41** | spinlock 與一把大鎖 | M–L | 階段十一 | 讓「關中斷就安全」暫時又成立 |
| **#42** | 兩顆 CPU 一起跑行程 🎯 | **L** | 階段十一 | 階段十一的目標 |
| **#43** | 拆開大鎖 | **L** | 階段十一 | 可以只做一部分 |
| **#44** | TCP：建立與結束連線 | **L** | 階段十二 | 階段十二（選修）從這裡起；階段十二到十五都在 2027-01-01 排定 |
| **#45** | TCP：收送資料 | **L** | 階段十二 | 和 pipe 一樣的 byte 流；對方收不下就等 |
| **#46** | TCP：重送與重排 | **L** | 階段十二 | 自己做一條會掉封包的線來測 |
| **#47** | 抓一個網頁（HTTP 客戶端）| M | 階段十二 | 只有 ring 3 的程式 |
| **#48** | 送網頁給瀏覽器（HTTP 伺服器）🎯 | **L** | 階段十二 | 階段十二的目標；加上 bind、listen、accept |
| **#49** | 一個行程，兩條執行緒 | **L** | 階段十三 | 先分清楚誰擁有什麼，還不准同時跑；不靠階段十二 |
| **#50** | 同一個行程在兩顆 CPU 上一起跑 | **L** | 階段十三 | Step 43 靠「只有一條執行緒」省掉的鎖，要還回來 |
| **#51** | futex、鎖與條件變數 🎯 | M–L | 階段十三 | 階段十三的目標：一份工作用兩顆 CPU 算 |
| **#52** | 圖形模式與 framebuffer | **L** | 階段十四 | 平常還是文字模式；不靠階段十二、十三 |
| **#53** | 滑鼠與按鍵事件 | M–L | 階段十四 | |
| **#54** | 疊起來的視窗 | M–L | 階段十四 | 先在一個程式裡做對 |
| **#55** | 別的程式的視窗（共用記憶體、poll）| **L** | 階段十四 | |
| **#56** | 視窗裡的 shell（pty）🎯 | **L** | 階段十四 | 階段十四的目標 |
| **#57** | 文字編輯器 | **L** | 階段十五 | 順便補上 rename 與方向鍵；不靠階段十二到十四 |
| **#58** | 編譯器的骨架：吐出跑得起來的 ELF | **L** | 階段十五 | |
| **#59** | 夠用的編譯器 🎯 | **L** | 階段十五 | 階段十五的目標：在 myVibeOS 裡寫、編、跑 |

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

- [x] **硬碟慢的時候寫檔會失敗**（PR #24 的 CI 偶發失敗時記下，Step 22 起就有）：`ata.c` 輪詢硬碟的上限是固定次數（`SPIN_LIMIT` 100 萬次，約 1 秒）。主機的硬碟一忙，寫入或 CACHE FLUSH 超過這個時間就被當成失敗：CI 有一次 `[test] ata: wrote LBA 385 failed`，shell 的 `echo … > 檔名` 也回 -5。重現：QEMU 的 `-drive` 加 `throttling.iops-write=2`，`[test] FAIL: fat write`。上限要放寬到真的壞掉才會碰到（ATA 規格允許 flush 超過 30 秒），並用這個變慢的硬碟當會紅的測試。
  - **修正**：`SPIN_LIMIT` 100 萬 → 3000 萬次（約 30 秒）。`scripts/qemu-check.sh` 加 `-d`（給 `-drive` 的選項），CI 多一步用一秒只准寫 2 次的硬碟開機、比對 `tests/slow-disk.expect`。**驗收**：修正前 `[test] ata: wrote LBA 385 failed` 或 `[test] FAIL: fat write`，修正後 ata、fat write 都 PASS。沒做的：system call 裡等硬碟時中斷是關的，等的這段時間計時器照樣停著（要用 IRQ14 才能睡著等）。

- [x] **ring 3 打開 TF 就整台停機**（做教學影片時查到，Step 14 起就有）：`isr_handler` 把 #DB（1）和 NMI、#MC 一起排除在「程式的錯」之外，但 ring 3 自己就能觸發它：`popfl` 打開 EFLAGS 的 TF 不用特權，下一條指令就 #DB，走到最後的 `Unrecoverable fault. System halted.`。
  - **修正**：排除的名單拿掉 1 號：#DB 來自 ring 3 時只結束那個程式（結束碼 -1）。kernel 自己在 ring 0 用的單步（Step 25 的測試）走 `isr_set_handler`，不受影響。**驗收**：SIGNAL.ELF 多兩個子行程，一個打開 TF 後接 `nop`，一個直接接 `int 0x80`；兩個都印 `ring 3 fault in pid N: Debug (#DB), killed`，開機測試照常跑完（修正前停在這裡）。沒做的：送 SIGTRAP 給程式、讓除錯器接手。

- [ ] **真的 82540EM：重置之後要等 EEPROM 讀完才能讀 MAC**（階段八補審時記下，PR #30 起就有）：網卡重置後自己把 MAC 從 EEPROM 抄進 RAL／RAH，要幾毫秒；`e1000_init` 在 RST 清掉之後馬上就讀，也沒有看 RAH 的 bit 31（位址有效）。讀到 0 的話，之後送出去的每個封包都寫錯自己的位址。QEMU 是立刻抄好的，測不到，所以不在補審裡改：有真的網卡可以試的時候，等約 5 ms（或等到讀完的那個位元）、再看 bit 31，沒有就放棄這張卡。這是照規格推論的，沒有在硬體上看過。

## 階段五（選修：多工、user mode、檔案系統、ELF）

> 2026-12-20 重排：原本的順序是檔案系統 → 多工 → system call。改成先做多工（面試最常問、也是後面每一步的地基），
> 再把 user mode 從 system call 拆出來（ring 3 與 TSS 是 `int 0x80` 的前提），檔案系統放在後面，
> 最後用 ELF 載入把四步串起來：從檔案系統讀出使用者程式、放進它自己的位址空間、在 ring 3 跑、用 system call 跟 kernel 說話。

- [x] **PR #13 — 多工與排程（context switch、PCB、round-robin）**　`L`（不可分割：沒有 context switch 就沒有排程可驗證）
  - **三大觀念**：①PCB（行程控制塊：pid、狀態、存起來的 esp、自己的 kernel stack）　②context switch：存 callee-saved 暫存器與 esp、換成另一個 task 的 esp、還原、`ret` 到它上次停下的地方　③round-robin：PIT 每 tick 扣時間片，用完就在 IRQ0 返回之前換下一個 task（搶佔式）；`task_yield()` 是自願讓出
  - **設計**：kernel thread（全部共用 kernel 的位址空間，第 17 步才分開）。PCB 與 4 KB 的 kernel stack 都從 heap 拿；新 task 的堆疊先「假造」成剛被 switch 出去的樣子，第一次被換進來時 `ret` 到 trampoline（`sti` → 呼叫進入函式 → 回來就 `task_exit`）。開機的 kernel_main 變成 pid 0（之後的 shell）。IRQ0 的 handler 只扣時間片、設「需要重排」；`irq_handler` **送完 EOI 之後**才呼叫 `schedule()`。結束的 task 變成 zombie，由別的 task 回收堆疊（不能在自己的堆疊上釋放自己的堆疊）。shell 加 `ps`。
  - **常見錯誤**：在送 EOI 之前就 switch（換過去的 task 可能很久才回到 irq_handler，這段時間 PIC 不送 IRQ0，排程停擺）；新 task 的假堆疊排列和 switch 的 pop 順序不一致（第一次換進去就跳到亂碼）；新 task 第一次執行時沒有 `sti`（從 IRQ0 裡換進來，IF=0，從此收不到中斷）；task 在自己的堆疊上 `kfree` 自己的堆疊；排程佇列在中斷裡被改到一半（改佇列時要關中斷）。
  - **驗收**：兩個 task 各迴圈 3 次、每次記一個字母再 `task_yield()`，記錄是 `ABABAB`；兩個從不讓出的 task 只靠計時器搶佔也都跑得到；結束的 task 被回收、`ps` 只剩 shell、heap 回到原本的大小。
  - **決策（PR #13）**：`struct task` 的 esp 放第一個欄位（`switch.S` 直接用 `(%eax)`）；所有 task 串成一個環，新 task 插在 pid 0 之前，建立順序 = 輪到的順序。`task_switch` 只推 ebp、ebx、esi、edi（cdecl 的 callee-saved），其餘狀態在呼叫者或中斷框架裡。新 task 的假堆疊由高往低是 trampoline、0×4；trampoline 自己 `sti`。時間片 5 tick（50 ms），`sched_tick` 只設旗標，`irq_handler` 在 EOI 之後呼叫 `schedule()`。zombie 由下一次 `schedule` 裡的 `reap` 回收（不包括目前的 task）。單一 CPU 的鎖是 `irq_save`/`irq_restore`（放在 io.h）：排程的環、heap 的三個入口、鍵盤的斷點、`ps` 的快照。shell 加 `ps`。自審：`ps` 原本邊走環邊印，改成先關中斷抄快照；`task_exit` 找不到可跑的 task 時印出原因再停。
  - **驗收**：`tasks: pid 0 = kernel (boot stack), round-robin, time slice 5 ticks`；`yield order: ABABAB`；C、D 從不讓出、30 個 tick 內都跑到（實驗：各被換進來 2 次）；回收之後剩 1 個 task、heap 合併回一塊（長到 4 頁，`mem` 是 32469 個空頁框、16272 bytes）；`ps` 只列 `0 running kernel`。實驗：先 schedule 後 EOI → `pic0: irr=01 isr=01`、EIP 停在 task_c；trampoline 不 `sti` → EFL=0x12；假堆疊排錯一格 → triple fault 重開機。

- [x] **PR #14 — User mode：ring 3 與 TSS**　`M–L`
  - **三大觀念**：①特權等級：CS 的低 2 位是 CPL，GDT 加 DPL=3 的 code / data 描述符　②TSS：ring 3 被中斷時 CPU 從 TSS 的 `esp0`/`ss0` 拿 kernel 堆疊（每次 context switch 都要更新 `esp0`）　③用 `iret` 「返回」到 ring 3：手動推 `ss`、`esp`、`eflags`、`cs`、`eip`
  - **設計**：kernel 自己建新的 GDT（`gdt.c`）：null、kernel code 0x08、kernel data 0x10、user code 0x1B、user data 0x23、TSS 0x28，`ltr`。使用者程式是一小段組語，獨立連結在 0x40000000、做成平面二進位、用 `.incbin` 放進 kernel；執行時複製到一個帶 `PG_USER` 的頁（PDE 與 PTE 都要 `PG_USER`），使用者堆疊另配一頁。`struct regs` 加 `useresp`、`ss`（從 ring 3 進來時 CPU 才會推）。例外來自 ring 3（`cs & 3 == 3`）時只殺掉那個 task，kernel 照常跑。
  - **常見錯誤**：只在 PTE 設 `PG_USER`、PDE 沒設（ring 3 一碰就 #PF）；忘了 `ltr` 或 `esp0` 沒更新（ring 3 一被中斷就 #TS / 堆疊踩壞）；`iret` 推的 selector 沒有把 RPL 設成 3（#GP）；中斷進來後段暫存器還是 user 的（isr_common 已經切 kernel data，要確認）；把 ring 3 的錯誤當成 kernel 的錯誤停機。
  - **驗收**：使用者程式把自己的 CS 寫進資料頁，kernel 讀到 0x1b（CPL 3）；它在 ring 3 迴圈期間計時器照樣搶佔（計數器有前進）；它執行 `cli` 觸發 #GP，kernel 印出「來自 ring 3、task 被終止」並繼續進 shell；從 ring 3 讀 kernel 的頁觸發 #PF（error code 的 U 位 = 1）。
  - **決策（PR #14）**：`gdt.c` 在 C 裡建六格 GDT（null、0x08、0x10、0x1B、0x23、TSS 0x28），`lgdt` 後重載段暫存器、far jump 重載 CS、`ltr`。TSS 只填 ss0 = 0x10、esp0、iomap_base = 104；PCB 多 `kstack_top`，`schedule` 在 `task_switch` 之前 `tss_set_kernel_stack`。`enter_user` 是檔案層級的組語（明講 `.text`）：換 user 資料段、推 ss/esp/eflags(IF)/cs/eip、`iret`。使用者程式 `user/ring3.S` 連結在 0x40000000（`user/user.ld`）、平面二進位、`kernel/user_blob.S` 用 `.incbin` 包進來；開頭 20 bytes 是和 kernel 共用的資料區（`struct ring3_shared`）。`map_page` 遇到 `PG_USER` 也打開 PDE 的 U/S。`struct regs` 加 `useresp`、`ss`。`isr_handler`：例外來自 ring 3 而且是程式的錯（排除 #DB、NMI、#BP、#OF、#DF、#MC）就 `task_exit`。payload 超過 48 個磁區，改成 62（讀到第一條磁軌的最後一個磁區；再大就要分次讀或改用 LBA）。自審：測試失敗時也殺掉還活著的 task、還頁；註解修正。
  - **驗收**：`gdt: ... TSS 0x28 loaded`；ring 3 讀到 cs = 0x1b、ss = 0x23；不讓出的迴圈照樣被搶佔；`cli` → #GP（eip 0x40000039）只結束 pid 5；讀 0x100000 → `#PF (protection, read, user)`、error code 0x5，只結束 pid 6；`mem` 少 1 個空頁框（0x40000000 那一區的 page table）。實驗：monitor 看到 CPL=3、CS=001b、TR=0028；PDE 不開 U/S → 第一條指令就 #PF；esp0 不更新 → kernel_main 的堆疊被蓋、跳到 0x8FF2D；cs 推 0x18 → #GP err=0x18。

- [x] **PR #15 — System call 介面（`int 0x80`）**　`M`
  - **三大觀念**：①DPL=3 的 IDT gate（DPL=0 的 gate 從 ring 3 打會 #GP）　②呼叫慣例：`eax` = 號碼，`ebx`/`ecx`/`edx` = 參數，回傳值寫回 `regs->eax`　③不信任使用者給的指標：位址範圍要在 user 區、頁要存在且帶 `PG_USER`
  - **設計**：`syscall.c` 的分派表：`exit`、`write`、`getpid`、`yield`。錯誤回負的 errno（`-EFAULT`、`-ENOSYS`、`-EBADF`）。使用者程式改用 C 寫（`user/` 目錄、freestanding、自己的 `syscall.h` inline 組語），仍連結成 0x40000000 的平面二進位。shell 加 `run`（跑內建的使用者程式、等它結束、印出結束碼）。
  - **常見錯誤**：gate 的 DPL 沒設 3；在 syscall 裡直接解參考使用者指標（kernel 的頁被讀走、或 #PF 在 kernel 裡）；修改 `regs->eax` 之外的暫存器忘記還原；`exit` 之後還返回到使用者程式。
  - **驗收**：使用者程式透過 `write` 印出 `hello from ring 3`、`getpid` 拿到自己的 pid；傳 kernel 位址給 `write` 回 `-14`（EFAULT）；不存在的號碼回 `-38`（ENOSYS）；`exit(7)` 之後 kernel 印出結束碼 7。
  - **決策（PR #15）**：號碼與錯誤碼只放在 `kernel/syscall_nr.h`（只有 `#define`，kernel 與使用者程式都 include）：exit 0、write 1、getpid 2、yield 3；EBADF 9、EFAULT 14、EINVAL 22、ENOSYS 38。`idt.c` 的 `set_gate` 多一個 type_attr 參數，`idt_set_gate_user` 用 0xEE（DPL 3）。`syscall_stub` 和 IRQ 的 stub 同一個模子（推 0 與 0x80、`INT_COMMON syscall_common, syscall_handler`），回傳值寫進 `regs->eax`、`popa` 帶回去。分派表用指定初始化，號碼超界或空格回 `-ENOSYS`。`sys_write` 先檢查 fd（只有 1）、長度（≤ 4096）、再用 `paging.c` 的 `user_range_ok`（處理加法溢位，每一頁的 PDE 與 PTE 都要 present 且 U/S）。使用者程式用 C 寫：`user/crt0.S`（`.text.start`，call main、把 eax 交給 exit）、`user/ulib.h`（inline 組語的 `syscall3` 與 write/getpid/yield/puts/putd）、`user/hello.c`；`user.ld` 把所有段排成一塊平面二進位。task 多 `exit_code` 與 `joinable`：joinable 的 zombie 不被 reap，`task_wait` 收走結束碼後才回收；被殺的 task 結束碼 -1。`process.c` 的 `process_run`：配程式頁與堆疊頁、複製、堆疊頁清 0、`task_spawn(…, joinable)`、`task_wait`、讓出一次讓 reap 回收、解除映射還頁框。shell 加 `run hello`。自審：joinable 要在 task 上環之前設好；`task_wait` 失敗要回報；被殺的結束碼 -1；使用者堆疊頁清 0。
  - **驗收**：`syscall: int 0x80 gate (DPL 3): exit write getpid yield`；hello（pid 7）印出 `hello from ring 3`、`my pid is 7`；write 給 kernel 位址與沒映射的位址都回 -14；號碼 99 回 -38；fd 2 回 -9；`exited with code 7`；`run hello` 在 shell 裡再跑一次（pid 8、結束碼 7）；開機測試的 task 都在進 shell 之前回收（`ps` 只剩 kernel）。實驗：0x80 設成 DPL 0 → #GP err=0x402（eip 0x400000A6）、task 結束碼 -1；`sys_write` 不檢查 → 洩漏 page directory 第 0 格（23 10 10 00），沒映射的位址讓 kernel 自己 #PF 停機；忘了寫 `regs->eax` → getpid 拿到 2、syscall 99 回 99。

- [x] **PR #16 — RAM disk 與簡易 FAT 檔案系統**　`L`
  - **三大觀念**：①block device：以 512 bytes 磁區為單位讀寫的介面，RAM disk 是「放在記憶體裡的磁碟」　②FAT12 的佈局：boot sector 的 BPB → FAT → 根目錄 → 資料區；檔案 = FAT 裡的一串 cluster　③8.3 檔名與目錄項（32 bytes）
  - **設計**：`scripts/mkfat.py`（只用 Python 標準函式庫）把 `fs/` 目錄做成 FAT12 映像；`os.img` = boot ++ stage2 ++ 檔案系統映像。stage2 在 real mode 用 `int 0x13` 的 AH=42h（LBA 擴充讀取）把它讀到固定位址（第一個 1 MB 裡，PMM 不會配出去），kernel 當成 RAM disk。FAT 驅動只讀：掛載時檢查 BPB、`fs_open`/`fs_read` 照 cluster 鏈讀。shell 加 `ls`、`cat`。
  - **常見錯誤**：FAT12 一個項目 12 bits，奇數與偶數項目的取法不同；忘了 cluster 編號從 2 起算；目錄項的第一個 byte 是 0x00（之後都空）與 0xE5（刪除）沒處理；檔名的空白填充與大小寫；讀檔時超過檔案大小（最後一個 cluster 只用一部分）。
  - **驗收**：開機印出 FAT12 的 BPB 重點（每磁區 bytes、FAT 數、根目錄項數）；`ls` 列出檔名與大小；`cat` 一個跨好幾個 cluster 的檔案內容完整；`cat` 不存在的檔案印錯誤訊息。
  - **決策（PR #16）**：載入改由 Stage 1 做（不是 stage2）：`boot.S` 用 `AH=41h` 確認擴充（CF、BX=0xAA55、CX bit 0），`read_lba` 用 DAP 分批讀，一次最多 32 個磁區、只推段、不跨 64 KB 邊界、重試時重填 DAP；先讀 kernel（LBA 1 起 128 個 → 0x7E00），再讀 FAT12 映像（256 個 → 0x60000）。磁區數與位址只寫在新的 `kernel/layout.h`：`boot.S` 改由 `$(CC)` 組譯（先過 cpp）、Makefile 用 sed 讀出來（讀不到就 `$(error)`）。`PMM_LOW_LIMIT` 預設改成 `RAMDISK_ADDR`。`scripts/mkfat.py`：根目錄 64 項、一個 cluster 一個磁區、兩份 FAT；第 k 個 cluster 是 2 + (7k mod 249)（故意散開、奇偶交錯）；另放卷標與一個 0xE5 的刪除項；日期寫死；跳過隱藏檔與子目錄。`ramdisk.c` 是 block device（以磁區讀、檢查範圍不溢位）。`fat.c`：BPB 全部用算的（cluster ≥ 4085 拒絕、FAT 要裝得下最後一項）、`fat_next` 分奇偶、`fat_dir` 跳過 0x00 / 0xE5 / 長檔名 / 卷標 / 子目錄、0x05 換回 0xE5、`fat_open` 不分大小寫、`fat_read` 截到檔案大小、照鏈走、鏈斷或繞圈回 -1、大小比磁碟還大一開始就拒絕。shell 加 `ls`、`cat`。fs/ 放 README.TXT（1 個 cluster）、NOTES.TXT（4 個）、EMPTY.TXT（0 個）。
  - **驗收**：`ramdisk: 256 sectors (128 KB) at 0x00060000`；`fat: FAT12, 512 bytes/sector, 1 sector/cluster, 2 FATs of 1 sector, 64 root entries, data from sector 7, 249 clusters`；根目錄只列三個檔案；NOTES.TXT 的鏈 2 9 16 23；整檔 1600 bytes、最後一行 `30 end of notes`；跨 cluster 從 500 讀 20 bytes 一致；EMPTY.TXT 讀到 0；NOSUCH.TXT 找不到；`ls` 3 個檔案 1731 bytes；`cat notes.txt` 30 行完整；`cat nosuch.txt` 印錯誤。payload 33000 bytes（替身）。實驗：KERNEL_SECTORS 改回 62 → 建置時 `stage2 image is 33000 bytes > 31744`；不看 FAT（c + 1）→ 讀到第 10 行一半後全是 0；奇數項也取低 12 位 → 鏈 2 9 256、FAT 測試失敗；不跳過卷標與 0xE5 → 根目錄多出 VIBEOS 與 M-eLDFILE.TXT。

- [x] **PR #17 — 載入 ELF：從檔案系統執行使用者程式**　`L`
  - **三大觀念**：①ELF 標頭與 program header：只看 `PT_LOAD` 段（`p_vaddr`、`p_filesz`、`p_memsz`，多出來的部分是 .bss 要清零）　②每個行程自己的 page directory：kernel 那幾個 PDE 共用，使用者區私有；context switch 時換 CR3　③行程的生命週期：建立位址空間 → 載入 → 進 ring 3 → `exit` → 收回頁框與頁表
  - **設計**：使用者程式連結成 ELF 放進檔案系統（取代 #15 的 `.incbin`）。`elf.c` 驗證 magic、32-bit、i386、可執行檔，逐段配頁、複製、清 .bss。task 多一個 CR3；`switch` 時有變才寫 CR3。shell 的 `run` 改成從檔案系統找檔案。
  - **常見錯誤**：只複製 `p_filesz`、沒把 `p_memsz` 多出來的部分清零；段不是頁對齊時算錯要映射的頁；載入時寫的是「目前的」位址空間而不是新行程的；行程結束沒收回頁框（`mem` 越用越少）；不檢查 ELF 欄位就相信它（`p_vaddr` 指到 kernel 區）。
  - **驗收**：`run HELLO.ELF` 從 FAT 讀出、載入、在 ring 3 印出訊息並回傳結束碼；同一個程式同時跑兩份，同一個虛擬位址上的全域變數各自獨立；壞掉的 ELF（magic 不對）被拒絕；跑完之後 `mem` 的空頁框回到原本的數字。
  - **決策（PR #17）**：使用者區定為 0x40000000–0x7FFFFFFF（PDE 256–511）。`paging.c`：`pd_create` 抄 kernel 的 PDE、使用者區清空並登記在 `live_pds`；kernel 之後新建 kernel 區的 page table 時 `share_kernel_pde` 補進每一份；`pd_map` 只准使用者區；`pd_destroy` 還頁、頁表、目錄；`paging_switch` 只在 CR3 不同時寫；`user_range_ok` 改查目前的 CR3。PCB 多 `cr3`（0 = kernel）與 `arg`，`task_spawn_in`；`schedule` 在 `task_switch` 前 `paging_switch(next->cr3)`。`elf.c`：驗證 magic、32 位元小端序、i386 執行檔、program header 表、每段 filesz ≤ memsz、段整個在使用者區（不碰堆疊頁、不溢位）、段的資料在檔案裡、進入點在有 X 的段；第一趟配頁映射（有 PF_W 才可寫）加堆疊頁，第二趟關中斷切 CR3、整頁清 0、`fat_read` 直接讀進虛擬位址（依賴 CR0.WP 沒開）；失敗分 `ELF_BAD` 與 `ELF_NO_MEMORY`。`process.c`：`process_spawn`（行程表先佔格）/ `process_wait`（task_wait → 讓出讓 reap → pd_destroy）/ `process_run`。`user/elf.ld` 用 PHDRS 明講兩段（text r-x、data rw- 對齊下一頁），hello 與 counter 都連結成 ELF 放進 fs.img（hello 不再編進 kernel）；`scripts/badelf.py` 做 BAD.ELF、EVIL.ELF；mkfat 的額外檔案排在 fs/ 之後（文字檔的 cluster 不受 ELF 大小影響）；`fat_selftest` 只印文字檔的大小。開機順序改成 FAT 在 system call 之前。shell 的 `run` 沒有副檔名就補 .ELF。
  - **驗收**：`elf: COUNTER.ELF: entry 0x40000000, 2 PT_LOAD segments`；兩份都印 `counter: value is at 0x40001000`、各自回傳自己的 pid（8、9）；BAD.ELF（bad magic）、EVIL.ELF（segment at 0x00100000）被拒絕；兩份結束後空頁框一個不少；`run hello` 從檔案系統載入（pid 10）；`mem` 還是 32468、heap 兩塊。實驗：共用一份 page directory → 兩份都回傳 9；schedule 不換 CR3 → #PF at 0x40000000（error code 4），結束碼 -1；拿掉段位址的檢查 → EVIL.ELF 被「進入點不在可執行段」擋下。


## 階段六（選修：shell 進 ring 3、檔案寫回硬碟）

> 2026-12-20 排定。階段五結束時，使用者程式只能用 exit、write、getpid、yield，shell 還在 kernel 裡，檔案系統唯讀、只在記憶體裡。
> 這個階段的目標是讓 shell 變成一個普通的 ring 3 程式（SHELL.ELF），它需要的每一件事（讀檔、讀鍵盤、啟動別的程式）都經過 system call；
> 再加上硬碟驅動與可寫的 FAT12，寫進去的檔案重開機之後還在。順序：先補 kernel 碰使用者記憶體的洞（#18），再加 system call（#19、#20），
> 用它們把 shell 搬出去（#21），最後換成真的硬碟（#22）、讓檔案系統可寫（#23）。

- [x] **PR #18 — Kernel 遵守頁的權限：CR0.WP 與 copy_from_user / copy_to_user**　`M`
  - **三大觀念**：①`CR0.WP`（bit 16）：沒開時 ring 0 寫入不看 PTE 的 R/W 位元，唯讀頁照寫；開了之後 kernel 寫唯讀頁一樣 #PF（copy-on-write 的前提）　②kernel 碰使用者記憶體只走 `copy_from_user` / `copy_to_user`：先檢查整段範圍（寫進去的那一邊還要檢查 `PG_WRITE`）、再複製，失敗回 `-EFAULT`　③「先檢查再用」：檢查之後到複製完之前，那段使用者頁不能被拿走（單一 CPU、使用者程式單執行緒，這裡成立；多核心的 kernel 改成「複製時出 #PF 再修正」）
  - **設計**：`paging_init` 開 CR0.WP。`user_range_ok` 多一個「要寫」的參數。`copy_from_user`、`copy_to_user` 放在新檔 `kernel/uaccess.c`，`sys_write` 改用 `copy_from_user`（kernel 堆疊上的小緩衝區，分段複製），不再直接解參考使用者指標。ELF loader 原本靠 WP 沒開才寫得進唯讀的 text 頁：改成先映射成可寫、讀完再拿掉 `PG_WRITE`（`invlpg`）。
  - **常見錯誤**：開了 WP 卻沒改 loader（載入第一個程式就在 kernel 裡 #PF，整台停下）；`copy_to_user` 只檢查 present 與 U/S、沒檢查 R/W（WP 開了也只是把錯誤從「默默寫進去」變成「kernel 自己 #PF」）；system call 裡還有直接解參考使用者指標的地方；範圍檢查的加法溢位。
  - **驗收**：開機印出 `CR0.WP = 1`；開機測試：kernel 直接寫一個唯讀的使用者頁 → `#PF (protection, write, kernel)`；`copy_to_user` 到唯讀頁回 -14、到可寫頁成功；`copy_from_user` 從 kernel 位址回 -14；hello、counter、`run hello` 照舊。
  - **決策（PR #18）**：`paging_init` 開完分頁接著設 CR0.WP（bit 16）。`user_range_ok` 多一個 `write` 參數：要寫的話 PDE 與 PTE 都要有 `PG_WRITE`。新檔 `kernel/uaccess.c`：`copy_from_user` / `copy_to_user` 先檢查整段範圍，通過才複製，否則回 `-EFAULT`、一個 byte 都不碰；system call 不再直接解參考使用者的指標。`sys_write` 每 128 bytes 抄進 kernel 堆疊再印，中途抄不到就回傳已經寫出去的數量（一個都沒寫才 `-EFAULT`，和 Linux 一樣）。ELF loader：第一趟一律映射成可寫，第二趟讀完之後把沒有被可寫段蓋到的頁改回唯讀（這時 CR3 就是新的那份，`pd_map` 順便 `invlpg`）。`isr_set_handler` 回傳原本的 handler，讓測試能暫時換掉 #PF 的 handler 再換回來。開機測試 `uaccess_selftest` 排在 elf 之後。自審：`sys_write` 每段另外在頁邊界截斷（跨進壞頁時先印出前面合法的部分）、長度 0 照樣檢查指標；開機測試加一行，直接查 loader 載入後 text 頁沒有 W（漏掉這一步其他測試照樣全綠）；⑤ 失敗有自己的訊息。payload 40684 bytes（替身）。
  - **驗收結果（PR #18）**：`paging: CR0.WP = 1`；COUNTER.ELF 載入後 text `P U -`、data 與堆疊 `P U W`；kernel 寫唯讀頁 → `#PF (protection, write, kernel)`；`copy_to_user` 唯讀頁 -14、可寫頁 0 並讀得回來；`copy_from_user(0x00100000)` -14；`copy_to_user(0x40001ffe, 4)` -14；`write(1, 0x40001ffc, 8)` 印 abcd 回 4；`write(1, 0x00100000, 0)` -14；`mem` 仍是 32468。實驗：不開 WP → kernel 寫入沒有 #PF；loader 一開始就唯讀 → 載入 HELLO.ELF 時在清 0 的迴圈 #PF 停機；`copy_to_user` 不查 W → kernel 在 `copy_to_user` 裡 #PF 停機。

- [x] **PR #19 — 檔案的 system call：open、read、close 與 fd 表**　`M–L`
  - **三大觀念**：①file descriptor：每個行程自己的 fd 表，小整數 → 開檔物件；0、1、2 是主控台，`open` 給最小的空號　②開檔物件記住目前的位移，`read` 讀多少就往前推多少，讀到檔尾回 0　③資源跟著行程走：`exit` 或被殺時關掉所有 fd，不然 heap 越用越少
  - **設計**：新檔 `kernel/file.c`：`struct file`（FAT 的檔案 + 位移）從 heap 拿；PCB 多 `files[8]`。`open(name)` 用 `copy_str_from_user` 拿檔名（有長度上限），`read(fd, buf, len)` 經過 kernel 的緩衝區再 `copy_to_user`，`close(fd)`。新的錯誤碼 ENOENT 2、EMFILE 24、ENAMETOOLONG 36。測試用的使用者程式讀 NOTES.TXT、並試各種錯誤。
  - **常見錯誤**：直接用使用者給的字串指標當檔名（沒檢查、沒長度上限）；fd 沒檢查範圍就拿來當陣列索引；同一個 fd 關兩次（double free）；行程結束沒關檔；`read` 把位移推過檔尾。
  - **驗收**：使用者程式分段讀完 NOTES.TXT（1600 bytes、最後一行 `30 end of notes`）；開不存在的檔案 -2；讀沒開的 fd -9；讀進唯讀的頁 -14；開滿 fd 表 -24；同一個 fd 關兩次第二次 -9；程式結束之後 heap 回到原本的大小。
  - **決策（PR #19）**：號碼 open 4、read 5、close 6；錯誤碼加 ENOENT 2、ENOMEM 12、EMFILE 24、ENAMETOOLONG 36，`NAME_MAX` 12（8.3 最多 12 個字）。新檔 `kernel/file.c`：`struct file` = FAT 的檔案 + 位移，從 heap 拿；PCB 多 `files[8]`（`TASK_MAX_FILES`），0–2 是主控台、不在表裡，`open` 從 3 起給最小的空號；fd 先檢查範圍再當索引。`copy_str_from_user`（uaccess.c）一個 byte 一個 byte 查、抄，最多 13 個 byte，沒碰到 0 就 -ENAMETOOLONG。`file_read` 每次最多 512 bytes 讀進 kernel 堆疊、再 `copy_to_user`，位移只推進交出去的部分。`file_close` 先清表格再 `kfree`。`task_exit` 呼叫 `file_close_all`；被 `task_kill` 的由 `reap` 補關。`write` 接受 fd 1 與 2（hello 的「沒開的 fd」改測 5）。測試程式 `user/files.c`（FILES.ELF）放進 fs.img。自審：`read` 和 `write` 一樣，長度 0 或已在檔尾也檢查指標；FAT 壞了回 -EIO（5）而不是 -EINVAL；補上 fd 2 的測試。
  - **驗收結果（PR #19）**：FILES.ELF（pid 10）：`open("notes.txt") = 3`；100 bytes 一次、16 次讀完 1600 bytes、第 17 次 0，最後一行 `30 end of notes`；nosuch -2、17 個字的名字 -36、kernel 位址的檔名 -14、`read(7)` -9、讀進唯讀 text 頁 -14；再開 5 6 7、第四個 -24；close 0、再 close -9；再開拿回 3；`write(2)` 回 39；`read(3, kernel, 0)` -14；結束時 5 個沒關的 fd 由 kernel 關掉，heap 前後一樣；`mem` 仍是 32468、16272 bytes。實驗：結束時不關檔 → heap 少 5 塊；close 不清表格 → double free、use after free、表永遠是滿的；直接用使用者的檔名指標 → 太長與 kernel 位址都變成 -2。payload 42336 bytes（替身）。

- [x] **PR #20 — 行程的 system call：spawn、wait 與讀鍵盤**　`M–L`
  - **三大觀念**：①`spawn(name)`：kernel 一次做完 fork + exec 的事（建位址空間、載入 ELF、排進佇列），回傳 pid　②父子關係與 `wait(pid, &code)`：只能等自己的子行程（不然 -ECHILD）；子行程的結束碼留到父行程收走（zombie）；父行程先結束時，子行程交給 pid 0　③阻塞的 system call：`read(0, …)` 沒有按鍵時讓出 CPU 等，中斷照常進來；有按鍵就回傳現有的字元
  - **設計**：行程表記下父行程的 pid。`SYS_SPAWN`、`SYS_WAIT`（結束碼用 `copy_to_user` 寫回）、`read` 的 fd 0 接 `keyboard_getchar`。新的錯誤碼 ENOEXEC 8、ENOMEM 12、ECHILD 10。
  - **常見錯誤**：在 system call 裡用關著中斷的 busy loop 等鍵盤（IRQ1 進不來，永遠等不到）；`wait` 不檢查是不是自己的子行程；結束碼還沒被收走就回收 PCB；父行程先結束、子行程變成永遠沒人收的 zombie。
  - **驗收**：使用者程式 spawn 兩份 COUNTER、各自 wait 拿到各自的 pid；spawn 不存在的檔案 -2、壞掉的 ELF -8；wait 不是自己子行程的 pid -10；從 shell 執行讀鍵盤的程式，打一行字，它印出讀到的內容。
  - **決策（PR #20）**：號碼 spawn 7、wait 8；錯誤碼加 ENOEXEC 8、ECHILD 10。`process.c` 的行程表多 `parent`（spawn 時的 `task_current()->pid`，pid 最後才填）；`process_wait` 只找「pid 對、而且 parent 是呼叫者」的那一格。`process_exited(pid)` 把它的子行程的 parent 改成 0：`task_exit` 與 `task_kill` 都呼叫。`sys_spawn` 用 `copy_str_from_user` 拿檔名，錯誤對應 -ENOENT / -ENOEXEC / -ENOMEM；`sys_wait` 先檢查放結束碼的地方可寫（0 = 不要結束碼），不行就 -EFAULT、不等。`read` 的 fd 0 是鍵盤：沒有按鍵就 `sti; hlt; cli` 等下一個中斷，有了就把緩衝區裡現有的（最多 len、最多 64 個）一次交出去；不回顯。測試程式 `user/spawn.c`（每一行先組好、一次 write，避免和子行程的輸出攪在一起）與 `user/echoline.c`。開機的按鍵多一段，CI 的 timeout 40 → 60 秒。自審：孤兒原本沒人收（PCB、頁、行程表的格子一直漏）→ 行程表多 `orphan` 旗標，pid 0 用 `process_reap_orphans` 收已經結束的孤兒（kernel shell 等按鍵時、開機測試裡），不在中斷裡回收（PMM 與頁表沒有鎖）；`keyboard_getchar` 整段關中斷（兩個 task 同時要字元時不會拿到同一個 scancode）；`wait` 只檢查、不先寫放結束碼的地方；`read(0)` 先確認整段放得下才從鍵盤緩衝區拿；`process_wait` 跳過空格與還沒填好的格子。
  - **驗收結果（PR #20）**：SPAWN.ELF（pid 11）：同時 spawn 兩份 COUNTER 得到 12、13，兩份的輸出和 SPAWN 交錯，wait 各拿到結束碼 12、13；`nosuch.elf` -2、`BAD.ELF` -8；再 wait(12)、wait(0)、wait(自己) 都 -10，放結束碼的變數還是 42；結束碼指到 kernel -14、不等，再 wait(14) 拿到 14；spawn 15 不等就結束，15 由 pid 0 收走，所有頁框都還回來。shell 的 `run echoline` 打 hi there，ECHOLINE 印出 8 個字、結束碼 8。實驗：wait 不查父子關係 → SPAWN 卡在 wait(自己)；pid 0 不收孤兒 → 行程表留著 15、少 5 頁；`read(0)` 關著中斷空轉 → 整台機器停住。payload 43924 bytes（替身）。

- [x] **PR #21 — Shell 搬到 ring 3**　`M–L`（把 #18–#20 串起來）
  - **三大觀念**：①kernel 與 shell 分家：shell 只是一個普通的使用者程式，換掉它不用重編 kernel　②pid 0 變成 init：開機最後 spawn SHELL.ELF、等它，它結束就再啟動一個；順便回收沒人收的孤兒行程　③system call 是唯一的介面：`ls`、`ps`、`mem`、`uptime`、`reboot` 需要的資訊各自經過一個 system call
  - **設計**：`kernel/shell.c` 搬到 `user/shell.c`，行編輯改用 `read(0)` / `write(1)`。新的 system call：`readdir`（根目錄的第幾個檔案）、`sysinfo`（tick、空頁框、heap、丟掉的 scancode）、`ps`（task 的快照）、`reboot`。`sleep` 在使用者端用 tick 數加 `yield` 做。kernel 不再有 shell。
  - **常見錯誤**：把 kernel 的結構原封不動丟給使用者（指標、kernel 位址漏出去）；shell 結束之後系統沒有任何東西在讀鍵盤；init 本身結束；shell 的行緩衝區放在唯讀的段。
  - **驗收**：開機最後 `init: started SHELL.ELF`；Step 12 起 shell 的每一個驗收（help、echo、Backspace、uptime、mem、ps、sleep 丟 scancode、run、ls、cat）照樣通過，但都是 ring 3 的 shell 透過 system call 做的；`exit` 之後 init 啟動一個新的 shell。
  - **決策（PR #21）**：號碼 readdir 9、sysinfo 10、ps 11、reboot 12。給使用者的資料是 `syscall_nr.h` 裡另外定義的 `struct dirent`（size、name[16]）、`struct sysinfo`（8 個 32 位元欄位）、`struct psent`（pid、state[12]、name[16]）：沒有指標、沒有填充空隙，kernel 先在堆疊上清成 0、一欄一欄填，再 `copy_to_user`。`init_run`（新檔 `kernel/init.c`）：spawn SHELL.ELF，shell 活著就收孤兒、`hlt`，變成 zombie 才 `process_wait`；找不到或不是 ELF 就停在收孤兒的迴圈裡，記憶體或行程表不夠就等一秒再試；shell 活不到一秒就先等一秒再重啟。`read(0)` 拿到 Enter 就返回（一行一行），後面的按鍵留給下一個讀者；改之前 sleep 測試丟掉的 scancode 在 0 與 1 之間跳。clear 寫 `'\f'`，`vga_putchar` 把它當成清畫面。sleep 照設計在使用者端看 tick、`yield`。reboot 不檢查呼叫者（沒有使用者帳號；章裡寫明 Linux 用 CAP_SYS_BOOT）。自審：init 遇到暫時失敗會重試、重啟之間有間隔；ps 的個數是負的回 -EINVAL（先補期望 `ps(max -1) = -22`，修之前是 -14）；run 補上 .ELF 後名字太長時印 no such file；wait 失敗時印出錯誤。
  - **驗收結果（PR #21）**：`init: started SHELL.ELF (pid 16)`；Step 12 起的 shell 驗收全部由 ring 3 的 shell 通過；`mem: 32462 free frames (126 MB); heap 4 pages, 3 blocks, 12144 bytes free`；ps 列出 `0 ready kernel`、`16 running SHELL.ELF`；hello 是 pid 17；ls 列出 11 個檔案；`exit` 之後 `init: SHELL.ELF (pid 16) exited with code 0; starting a new one`、`init: started SHELL.ELF (pid 19)`、`echo again` 有回應。實驗：init 不重啟 → 打 exit 之後沒人讀鍵盤；readdir 直接抄 `struct fat_file` → ls 印出 `S.TXT 1163153230` 之類的東西；行緩衝區放進唯讀段 → 每個 shell 打第一個字就 #PF、init 每秒重啟一次。payload 42416 bytes（替身），比 Step 20 少 1508 bytes。

- [x] **PR #22 — ATA PIO 硬碟驅動**　`L`（使用者 2026-12-20 要求加入）
  - **三大觀念**：①ATA 的 I/O port（0x1F0–0x1F7、控制暫存器 0x3F6）與 PIO：資料由 CPU 一個 word 一個 word 搬　②狀態暫存器的 BSY、DRQ、ERR 與等待的順序；IDENTIFY 確認磁碟在不在、有多大　③LBA28 定址與 block device 層：FAT 只認「以磁區讀寫」的介面，底下從 RAM disk 換成真的硬碟
  - **設計**：新檔 `kernel/ata.c`：主通道 master，輪詢（關掉 IRQ14），`ata_read` / `ata_write` / cache flush。block device 加上寫入；FAT 改從硬碟上的分割區（kernel 後面那一段磁區）讀。Stage 1 不再把檔案系統讀進記憶體。
  - **常見錯誤**：送命令前沒等 BSY 清掉；讀資料前沒等 DRQ；選了磁碟之後沒等 400 ns；寫完沒送 cache flush；LBA 的高 4 位沒放進磁碟選擇暫存器；把整個映像的 LBA 和分割區內的 LBA 搞混。
  - **驗收**：開機印出 IDENTIFY 的型號與磁區數；寫一個測試磁區再讀回來一致；QEMU 結束之後在主機上讀 os.img，看到 kernel 寫進去的那些 bytes；FAT 的開機測試從硬碟照樣通過。
  - **決策（PR #22）**：`kernel/ata.c`：主通道 master、PIO、輪詢（寫 0x3F6 的 nIEN 關掉 IRQ14）；每次存取「等 BSY → 選磁碟、等 400 ns → 磁區數與 LBA → 命令、等 400 ns → 每個磁區等 BSY = 0 且 DRQ = 1、搬 256 個 word、等 400 ns」；寫完先等 BSY、看 ERR/DF，再送 CACHE FLUSH（0xE7）。每一個等待都有上限（約 1 秒）。IDENTIFY 確認有硬碟、是 ATA、支援 LBA，記下 word 60–61 的磁區數，讀寫都擋住超出範圍的 LBA。block device 換成 `kernel/disk.c`（取代 ramdisk.c）：FAT 的磁區號 + FS_LBA（129）、範圍檢查。Stage 1 只讀 kernel；`layout.h` 的 RAMDISK_* 換成 FS_SECTORS、FS_LBA、SCRATCH_LBA，PMM 的 bitmap 上限改成 0x80000。os.img 最後多一個全 0 的磁區給寫入測試；`scripts/disk-check.py` 在 QEMU 結束後檢查它、檢查完清回 0（CI 也跑）。自審：寫完沒等 BSY 就 flush、命令與每個磁區後沒等 400 ns、IDENTIFY 後 BSY 還在就讀暫存器（照規格修；QEMU 測不出來）；寫入測試只在 boot sector 是 55 aa 而且 OEM 名稱是 VIBEOS 時做（先補期望）。
  - **驗收結果（PR #22）**：`ata: primary master "QEMU HARDDISK", 386 sectors (193 KB), LBA28, polling`；讀 LBA 129 得到 55 aa、OEM VIBEOS；寫 LBA 385、讀回 512 bytes 一致；`disk: file system at LBA 129, 256 sectors (128 KB)`；FAT 與之後所有讀檔的測試從硬碟照樣通過；主機上 `disk-check.py` 看到 `vibeOS ATA write test, LBA 385`。實驗：不等 DRQ → 讀到 00 00、之後每次錯開一個、根目錄亂碼；disk_read 忘了加位移 → `fat: only 512-byte sectors`。payload 45068 bytes（替身），比 Step 21 多 2652 bytes。

- [x] **PR #23 — 可寫入的 FAT12：write、建檔、刪檔**　`L`
  - **三大觀念**：①配 cluster：在 FAT 裡找值是 0 的項目、串成鏈，兩份 FAT 都要寫　②寫入的順序：先寫資料、再寫 FAT、最後寫目錄項（中途當機頂多漏掉幾個 cluster，不會出現指向垃圾的檔案）　③刪除：目錄項第一個 byte 寫 0xE5，鏈上的 cluster 還成 0
  - **設計**：`fat_create`、`fat_write`（覆寫與加長）、`fat_unlink`，寫穿到硬碟。`open` 多一個旗標參數（建檔、清空），`write` 支援檔案的 fd，新的 `unlink`。shell 加 `echo … > 檔名` 與 `rm`。
  - **常見錯誤**：只寫第一份 FAT；FAT12 的奇數項寫回時蓋掉隔壁那一項的 4 bits；檔案長大時忘了把舊的最後一個 cluster 接到新的；刪檔沒還 cluster（空間越來越少）；目錄項的大小沒更新。
  - **驗收**：`echo hello disk > HELLO.TXT` 之後 `ls` 看得到、`cat` 印得出；寫一個跨好幾個 cluster 的檔案再讀回一致；`rm` 之後 `ls` 沒有它、空 cluster 數回到原本的數字；**同一個映像重開機一次，寫進去的檔案還在**。
  - **決策（PR #23）**：`fat.c` 加 `fat_set`（只改自己的 12 位）、`fat_flush`（照 BPB 每一份都寫）、`alloc_cluster`（從 2 起找第一個 0）、`free_chain`、`fat_create`（8.3、只收字母數字 _ -；直接比對 11 個 byte，撞到卷標、子目錄、唯讀檔就拒絕；已經有就清成 0 bytes）、`fat_write`（資料 → FAT → 目錄項；不准在檔尾後留洞）、`fat_unlink`（目錄項 0xE5 → 還 cluster）。`struct fat_file` 多記目錄項的位置。file 層：`open` 的第二個參數是 flags（`O_CREATE`），`write` 的 fd ≥ 3 寫檔案，新的 `unlink`（13）；每次讀寫前 `fat_refresh` 從目錄項更新；`open_count` 記每個目錄項被幾個 fd 開著，開著的不准刪或清空（-EBUSY）。shell 的 `echo … > 檔名` 與 `rm`。`qemu-check.sh` 每次從 os.img 複製 disk.img 來開，`-r` 接著開同一份（重開機測試 `tests/reboot.*`，CI 也跑）；`make run` 開複本、`make run-again` 接著開。開機測試的 mem 那一行不再比對頁框數（SHELL.ELF 的 text 頁數依工具鏈而不同）。自審：兩個 fd 寫同一個檔、開著的檔被刪（先寫 WFILE.ELF 的期望，拿掉修正確認讀出 abcde、cluster 漏掉）；卷標同名；unlink 分辨找不到（-2）與寫失敗（-5）；建檔前先配記憶體；echo 檢查 write 的結果。
  - **驗收結果（PR #23）**：`[test] fat write: BIG.TXT 1300 bytes in 3 clusters, read back: same`、兩份 FAT 一致、刪掉後空 cluster 回到原本（替身 121）；WFILE.ELF：兩個 fd 寫出 `abcde56789`、開著 unlink 與 creat 都 -16、關掉後 unlink 0、`creat("vibeos")` 與 `creat("bad*.txt")` -22；shell：`echo hello disk > hello.txt`、`cat` 得 hello disk、`rm` 之後 no such file、ls 13 個檔案含 KEEP.TXT 11 bytes；第二次開機 `cat keep.txt` 得 `still here`。實驗：拿掉更新與開著的檢查 → `T.TXT now reads "abcde"`、開著也刪得掉、cluster 漏掉；只寫第一份 FAT → `the two FAT copies on the disk DIFFER`。payload 51108 bytes（替身），比 Step 22 多 6040 bytes。

## 階段七（選修：行程之間怎麼合作）

> 2026-12-22 排定。階段六結束時，shell 是 ring 3 的程式、檔案寫得回硬碟，但每個程式都是孤島：拿不到參數、沒有自己的 heap、
> 等待靠 `yield` 空轉、只能由 kernel 一次做完的 `spawn` 啟動、輸出只能到主控台、卡住了也停不下來。
> 這個階段的目標是 shell 能跑 `cat notes.txt | wc`，而且 Ctrl+C 停得住卡住的程式。順序：先讓程式拿得到參數與記憶體（#24），
> 再讓等待的行程真的睡著（#25：pipe 與 signal 都建在它上面），把 spawn 拆成 fork 與 exec（#26），用 pipe 與 dup2 把行程接起來（#27），最後是 signal（#28）。
> 網路（網卡驅動、ping）與多核心都比較大，各自留給之後的階段（階段八與階段十一）。
>
> 開工時的餘裕（2026-12-22 用替身工具鏈在 main 9fa38a6 量的）：kernel 51108 / 65536 bytes（階段六從 Step 18 到 Step 23 長了約 10 KB）；檔案系統 249 個 cluster 用了 128、空 121，一個小程式佔 10–13 個。
> 兩邊大概都放得下，但每一步都要看。要加大的話：改 `KERNEL_SECTORS` 會移動 `FS_LBA` 與 `SCRATCH_LBA`（boot.expect、disk-check.py 裡的 129、385 要跟著改）；`FS_SECTORS` 變大會動到 mkfat.py 的 `FAT_SECTORS`（現在 FAT 只佔一個磁區，340 個以上的 cluster 就放不下）與 NOTES.TXT 裡寫的 249。
> 下面的 system call 號碼從 14 接著編，是預定的，實作時以 `syscall_nr.h` 為準。新的程式會用掉 pid、也會讓 `ls` 多幾個檔案，所以 boot.expect 後段的 pid 與檔案數每一步都要先改。

- [x] **PR #24 — 程式參數（argv）與使用者 heap（sbrk、malloc）**　`M–L`
  - **三大觀念**：①程式開始跑的那一刻，堆疊上已經有東西：kernel 在使用者堆疊頂放好字串、`argv[]`（以 0 結尾）與 `argc`，crt0 把它們交給 `main(argc, argv)`　②使用者 heap 分兩層：`sbrk` 向 kernel 要整頁、把 program break 往上推；`malloc` 在 ring 3 把頁切成小塊（和 Step 11 的 kmalloc 同一套，只是不在 kernel 裡）　③兩個位址空間之間搬資料要經過 kernel：呼叫者的 argv 在舊的 CR3 底下，新程式的堆疊在新的 CR3 底下，同一時間只看得到一邊
  - **設計**：
    - **argv**：`spawn(name, argv)` 用上第二個參數（現在的 `ulib.h` 傳 0，0 就當成只有 `argv[0]` = 檔名，舊程式不用改）。`sys_spawn` 先把指標陣列與字串用 `copy_from_user` / `copy_str_from_user` 抄進 kmalloc 的緩衝區（最多 8 個、合計 256 bytes，超過回 `-E2BIG` 7；不放在 4 KB 的 kernel 堆疊上），`process_spawn` 多收這一份，`elf_load` 在切到新 CR3 的第二趟把它排進堆疊頁。進入時的 esp 不再固定是 `USER_STACK_TOP`：PCB 多一個欄位，`user_entry` 傳給 `enter_user`。`crt0.S` 從 esp 讀 argc、算出 argv，推好再 `call main`。
    - **sbrk**（14）：`elf_load` 多回傳段的結尾（對齊到頁）當起點，PCB 記 `brk`。只准往上長（負數回 `-EINVAL`），上限在堆疊頁 0x403FF000 之前再空一頁不映射。頁當場配好、清 0，不做需求分頁：`user_range_ok` 只認已經存在的頁，沒配的頁交給 `read` 會拿到 -14。行程結束時 `pd_destroy` 本來就會還掉使用者區的每一頁。
    - **頁框分兩區**：page table 與 page directory 一定要在一對一映射的 4 MB 裡，現在使用者的頁也從最低的頁框配起。一個程式 `sbrk` 到 3 MB 就會把 1–4 MB 那 768 個頁框用光，之後誰都不能 spawn。PMM 加一個從 4 MB 以上配起、不夠才往下找的入口，給 `map_range` 與 `sbrk` 用（這些頁 kernel 都經過虛擬位址寫，不需要在 4 MB 以內）。
    - **程式**：`user/malloc.c`（first-fit、切開、合併）、CAT.ELF、WC.ELF（印行數、字數、bytes）、一個測 argv 與 malloc 的程式；Makefile 的連結規則要能多連一個 .o。shell 找不到內建指令時補 `.ELF` 去 spawn，`cat` 從內建指令表拿掉。`process_spawn` 成功時印的 `elf: …` 那一行改成只有開機測試印，不然每打一個指令都會多一行。
  - **常見錯誤**：切了 CR3 之後才去讀呼叫者的 argv（同一個位址，讀到的是新程式的頁）；`argv[i]` 填成 kernel 緩衝區的位址，而不是字串在新堆疊上的位址；忘了 `argv[argc] = 0`；只檢查 argv 陣列、沒檢查裡面每一個指標；`sbrk` 給的頁沒清 0（漏出上一個行程的資料）；`sbrk` 配到一半失敗沒把已經配的還回去；shell 對找不到的程式與太長的名字都要照舊印 unknown command（回來的是 -2 與 -36）。
  - **驗收**：測試程式印出 argc 與每一個 argv；參數太多回 -7、argv 指到 kernel 回 -14；`malloc` 要幾塊大小不同的、寫滿、釋放、再要，合併之後拿回同一個位址；一個行程 `sbrk` 超過 3 MB 時另一個程式照樣 spawn 得起來；結束後空頁框回到原本的數字。shell：`cat notes.txt` 由 CAT.ELF 印出、`wc notes.txt` 印 `30 335 1600`，`foo` 照舊是 unknown command。
  - **決策（PR #24）**：`struct exec_args`（argc、總長、位移、256 bytes 的字串）放在 kernel heap，`sys_spawn` 在呼叫者的 CR3 底下填好，`push_args`（elf.c）在新程式的 CR3 底下排進堆疊頁；沒給 argv 時 `process_spawn` 補一份只有檔名的，建 task 之前就還掉（不然 heap 前面會多一個洞）。進入點、esp、brk 用 `struct user_image` 交給 `task_spawn_in`，上環之前填好；PCB 96 → 112 bytes。和原本的設計不同的地方：①`ulib.h` 的 `spawn(name)` 保留，另外加 `spawnv(name, argv)`，舊程式一行都不用改　②測試程式分成 ARGS.ELF（argv）與 HEAP.ELF（malloc、sbrk）兩個　③`wc` 照 Unix 多印檔名　④`pmm_alloc_user_frame` 往下找時低處留 32 個（`PMM_LOW_KEEP`），不然記憶體少的機器上 heap 照樣會吃光 page table 要的頁框　⑤`USER_HEAP_LIMIT` 0x403FE000 也拿來檢查 ELF 的段，堆疊前那一頁任何人都不能映射　⑥`malloc` 的標頭記 `next`：程式自己也能 `sbrk`，兩次要來的空間中間可能不相連。「elf: …」那一行由 `process_set_verbose` 控制，init 開始就關掉；失敗的原因照印。
  - **驗收結果（PR #24）**：`args: argc = 4: [args] [one] [two words] []`、9 個參數與 257 bytes 都 -7、argv 或 argv[1] 指到 kernel 都 -14；`malloc 10, 100, 32 -> +16 +48 +176`、還中間那塊再要 50 拿回 +48、全部還掉後要 3000 拿回 +16；剩 5 個使用者頁框時 `sbrk` 10 頁回 -12、5 個都還在；`sbrk(3.5 MB)` 全是 0、這時 `spawn("COUNTER.ELF")` 照樣成功；HEAP.ELF 跑兩次後頁框全部收回。shell：`cat notes.txt` 由 CAT.ELF 印出、`wc notes.txt` 得 `30 335 1600 notes.txt`、`foo` 是 unknown command、`notes.txt` 是 `cannot run (-8)`。實驗：argv 填 kernel 的位址 → `#PF at 0xe0000041 (protection, read, user)`；使用者的頁從低處配 → spawn 回 -12；不清 0 → 第二次讀到 0xA5；失敗不還 → 空頁框變 0 個。payload 55800 bytes（替身），比 Step 23 多 4692 bytes。

- [x] **PR #25 — 阻塞與喚醒：wait queue、sleep、mutex 與 semaphore**　`M–L`
  - **三大觀念**：①BLOCKED 狀態：等待的行程離開排隊、不佔 CPU，事件發生時由別人（中斷或另一個行程）叫醒　②lost wakeup：「檢查條件」與「睡下去」之間不能有空隙，單一 CPU 上靠關中斷；醒來之後要再檢查一次條件（所以是 `while`、不是 `if`）　③mutex 與 semaphore 都是「一個數字 + 一條 wait queue」：拿不到就睡，放的人叫醒下一個
  - **設計**：
    - **排程**：`task_state` 加 `TASK_BLOCKED`（`syscall_nr.h` 的 `psent` 註解已經預留 "blocked"）。新檔 `kernel/wait.c`：`struct wait_queue`（FIFO，串在 PCB 的欄位上）、`sleep_on`、`wake_one`、`wake_all`；呼叫時中斷要關著。叫醒只是改成 READY 並設 `need_resched`，真正換過去由 `irq_handler` 在 EOI 之後做。`task_kill` 殺掉睡著的 task 要先從 wait queue 拿掉。
    - **pid 0 不准睡**：`schedule` 靠「pid 0 永遠可以跑」才一定找得到下一個，它就是 idle。pid 0 呼叫 `task_wait` 時維持讓出、沒有別人可跑才 `hlt`。`init_run` 的迴圈也改成有別的 READY 就讓出：現在它每一輪都 `hlt` 掉自己的整個時間片。
    - **換掉三個空轉的地方**：`task_wait`（`task_exit` 叫醒父行程）、`read_console`（IRQ1 叫醒；只按 Shift 之類沒有字元的，醒來看一下再睡）、shell 的 `sleep`（新的 `sleep(ms)` 15：PCB 記醒來的 tick，`sched_tick` 檢查）。
    - **mutex / semaphore**：給 kernel 用（行程之間還沒有共用記憶體，ring 3 用不到）。第一個使用者是 FAT：`fat.c` 的 `sec_buf`、`fat_buf` 是全域的，system call 裡中斷關著所以沒事，但 pid 0 開著中斷跑 `process_spawn`（重啟 shell）時可能讀到一半被換走，由另一個行程的 system call 換掉 `sec_buf` 的內容（讀程式碼推論的，還沒重現；先寫出會紅的測試）。鎖要在外層拿（`file.c`、`process_spawn`、`sys_readdir`），不能在 `fat_read` 裡拿：`elf_load` 第二趟換了 CR3，在那裡睡著，醒來時 `schedule` 會換回 `task->cr3`，接著就寫錯位址空間。
    - **PMM 的競爭**（PR #24 自審讀程式碼推論的，還沒重現）：`pmm_alloc_frame`、`pmm_free_frame` 沒有關中斷。pid 0 開著中斷重啟 shell 時，若在「看到空格」與「標成用掉」之間被換走，另一個行程的 `sbrk` 或 `spawn` 會拿到同一個頁框。先寫出會紅的測試（例如在中間讓出），再像 `kmalloc` 一樣用 `irq_save` 包起來。
    - 等硬碟仍然是輪詢；用 IRQ14 讓它睡著要先解決同一個 CR3 的問題，不在這一步。
  - **常見錯誤**：先檢查、再開中斷、才睡（喚醒剛好落在中間，永遠醒不來）；醒來沒有再檢查條件；在中斷 handler 裡呼叫會睡的函式；拿著 mutex 結束；tick 用 `now >= wake_at` 比（繞回時出錯，要用相減）；`sleep` 沒進位，睡得比要求的短；所有 task 都 BLOCKED 時沒有人可以跑。
  - **驗收**：一個 `sleep` 500 ms 的行程，期間狀態是 blocked、被換進來的次數不超過 2（改之前每一輪都會被換進來）；兩個 kernel thread 各把同一個變數讀出、讓出、加一寫回 100 次，不加 mutex 少於 200、加了剛好 200；semaphore 做的生產者與消費者，緩衝區滿了會停、順序不變；FAT 的競爭測試先紅後綠；`sleep 5` 照舊丟 1 個 scancode，`run echoline` 照舊讀得到整行。
  - **決策（PR #25）**：節點就是 PCB（`waiting_on`、`wait_next`），睡覺不用配記憶體；一個 task 一次只能睡在一條 queue 上。等子行程睡在「子行程 PCB 裡的 `exited`」，不用另外記父行程。鍵盤用 `wake_all`（醒來再看一次），mutex 與 semaphore 用 `wake_one`。`sleep(ms)` 無條件進位再加 1 個 tick。放 mutex 的人不是拿著的人、或自己鎖兩次，都印出原因停下來。`process_spawn` 拆出 `prepare`：從找到檔案到讀完它拿著同一把 `fat_lock`，中間不能有人刪它。**兩個競爭都先重現再修**：FAT 用 `disk_set_probe` 在每讀完一個磁區讓出一次（只在 IF = 1 的地方）；PMM 用 CPU 的單步（TF、#DB），在 `pmm_alloc_frame` 的每一條指令之後插隊要一頁，`pmm.c` 不用加測試用的程式碼。自審：單步測試原本會提早停（`irq_save` 存下 TF、`popf` 又打開），改成真的走完；`mutex_unlock` 加上檢查。`task_kill` 殺掉拿著鎖、或剛被叫醒還沒跑的 task 會漏掉鎖或叫醒，它只給開機測試用，Step 28 的 signal 不能用它。
  - **驗收結果**：`sleep(500)` 是 blocked、換進來 2 次（空轉的版本 158 萬次）；不加 mutex 少於 200、加了 200；生產者放 4 個就睡著，10 個照順序；修正前 `the SAME frame twice, 22 times` 與 `loading COUNTER.ELF while another task opens files went WRONG`，修正後都過；`sleep 5` 照舊丟 1 個。payload 62500 bytes，離上限 65536 只剩 3 KB：下一步要先調大 `KERNEL_SECTORS`。

- [x] **PR #26 — fork、exec 與 copy-on-write**　`L`（做的時候若 PR 太大，切成「fork + COW」與「exec」兩個，各自都能開機驗證）
  - **三大觀念**：①`fork` 回來兩次：子行程是父行程的複本，從同一條指令接著跑，只有 eax 不同（父拿到 pid、子拿到 0）　②`exec` 換掉位址空間、留下行程：pid、父子關係、fd 表不變，程式與堆疊全換　③copy-on-write：fork 只抄頁表、兩邊都改成唯讀並共用頁框，第一個寫的人 #PF，那時才複製那一頁（前提是 Step 18 的 CR0.WP：kernel 替使用者寫的時候也要遵守）
  - **設計**：
    - **fork**（16）：新的 PCB 與 kernel 堆疊，把父行程 system call 的 `struct regs` 整份抄到子行程堆疊的頂端、`eax` 改成 0；假堆疊的返回位址指到 `isr_stubs.S` 裡 `syscall_common` 還原暫存器的那一段（要多一個標籤），第一次被換進來就直接 `iret` 回 ring 3。行程表、`brk`、CR3 一起處理。
    - **共用開檔物件**：父子的 fd 指到同一個 `struct file`、共用位移，所以 `struct file` 加參考計數，`file_close` 減到 0 才釋放、才減 `open_count`。
    - **COW**：PTE 的 bit 9（CPU 不看的位元）當 `PG_COW`。`paging.c` 加 `pd_fork`：可寫的頁兩邊都拿掉 `PG_WRITE`、加上 `PG_COW`，本來就唯讀的 text 直接共用；抄完要清父行程的 TLB。PMM 的 bitmap 只記有沒有人用，加一個每頁 1 byte 的「多出來的使用者數」（從 heap 拿、預設 0），`pmm_free_frame` 遇到大於 0 就只減一。
    - **寫的時候複製**：`cow_break(virt)`：只剩自己在用就直接改回可寫，否則配新頁、經過 kernel 的一頁緩衝區複製（頁框可能在 4 MB 以外，不能用實體位址抄）。兩個地方會呼叫：`page_fault`（要在印 `#PF at` 之前就判斷，不然每次複製都印一行），以及 `user_range_ok` 的 write 檢查。後者不加的話，fork 之後第一次 `read` 進 .bss 就會拿到 -14。
    - **exec**（17）：`exec(name, argv)` 先把名字與參數抄進 kernel，在新的 page directory 載入成功之後才換 `task->cr3`、行程表的 `cr3` 與目前的 CR3，再還掉舊的那一份，改寫 `regs` 的 eip、esp 與通用暫存器。失敗就原封不動回傳錯誤，舊程式繼續跑。`spawn` 保留，init 與開機測試照用。
  - **常見錯誤**：fork 完沒清父行程的 TLB（父行程還用舊的可寫翻譯，寫進共用的頁，子行程看到了）；參考計數沒加就 `pd_destroy`（子行程一結束，父行程的頁被還掉、配給別人）；把真的唯讀的 text 也標成 COW（寫 text 不再被擋）；`exec` 先拆舊的位址空間才發現檔案不存在；`exec` 只改了 `task->cr3`、沒改行程表那一份（`process_wait` 還掉錯的）；fork 之後忘了 `struct file` 是共用的，兩邊各關一次變成 double free。
  - **驗收**：父子各印一行，pid 與回傳值對得上；fork 之後子行程改全域變數，父行程讀到的還是舊值；fork 當下使用者區只多用 page directory 與 page table 的頁框，之後寫一頁才多一頁（kernel 堆疊與 PCB 從 heap 來，另外算）；子行程 `read` 進還沒碰過的緩衝區成功；寫 text 照樣被殺；`exec("nosuch.elf")` 回 -2 而且程式還在跑；fork + exec CAT.ELF 印出檔案、wait 收到結束碼；全部結束後空頁框與 heap 回到原本的數字。
  - **決策（PR #26）**：做成一個 PR。`KERNEL_SECTORS` 128 → 192（kernel 67 KB），檔案系統移到 LBA 193、測試磁區 LBA 449。`task_spawn_in` 拆成 `task_new`（配好、填好）與 `task_link`（上環）；`INT_COMMON` 巨集多了 `\label_return` 標籤，子行程從 `syscall_common_return` 開始。「多出來的使用者數」是一張每頁框 1 byte 的表（128 MB 的機器約 32 KB，放 kernel heap）。`cow_break` 經過 kernel 的一頁 `cow_buf` 複製；沒有頁框時印 `copy-on-write, out of memory`、結束那個程式。`load_image` 給 spawn 與 exec 共用，從找檔案到讀完拿著 `fat_lock`。exec 連段暫存器一起重設。自審修掉三個競爭或漏洞：`process_spawn` 從上環到填好行程表要關中斷（不然子行程先 exec 會找不到自己那一格）、`pd_create` 找 `live_pds` 空格要關中斷、exec 沒重設段暫存器。`fork` 用在 `spawn` 之外，shell 先不改。
  - **驗收結果**：`fork() = 0`／`fork() = 40`，父行程的 value 還是 1；fork 三頁只用 2 個頁框，第一次寫多 1 個；子行程 read 進共用的頁成功；寫 text 被殺（-1）；exec 失敗回 -2、-8、-14；COUNTER 的結束碼等於 fork 給的 pid；同時 7 個子行程、第 8 個 -12；全部結束後頁框與 heap 回到原本。實驗：不清 TLB → 子行程看得到父行程 fork 之後寫的（原本的測試抓不到，補了一個）；不記人數 → value 變 2；`user_range_ok` 不認 COW → read 回 -14；text 也標 COW → 寫 text 沒被擋。

- [x] **PR #27 — pipe 與重導向：shell 的 `|` 和 `>`**　`M–L`（把 #24–#26 串起來）
  - **三大觀念**：①pipe 是 kernel 裡的一個環狀緩衝區，一頭寫、一頭讀：空了讀的人睡、滿了寫的人睡（Step 25 的生產者與消費者）　②fd 是間接的：程式只寫 fd 1，`dup2` 換掉 fd 1 指的東西，程式不用知道輸出去了哪裡　③檔尾由「寫端全部關掉」決定，所以每一個用不到的寫端都要關
  - **設計**：
    - **fd 0–2 變成真的 fd**：現在 `sys_read`、`sys_write` 直接把 0、1、2 當主控台，`file.c` 的 `lookup` 拒絕小於 3 的 fd，所以沒辦法重導向。`struct file` 加種類（主控台、FAT 檔案、pipe 的讀端與寫端），`files[0..2]` 指向一個共用的主控台物件（靜態的，不佔 heap）；讀寫都先查表再分派。`open` 從 0 起找最小的空號，一般程式照舊拿到 3。`spawn` 出來的行程繼承呼叫者的 0–2。
    - **pipe**（18）**、dup2**（19）：新檔 `kernel/pipe.c`：512 bytes 的環、兩條 wait queue、讀端與寫端是否還開著。空而且寫端全關 → 讀到 0；讀端全關 → 寫回 `-EPIPE` 32。關掉一端要叫醒另一端。
    - **shell**：`echo` 自己處理的 `>` 拿掉，改成 shell 對每一個指令都認得 `|` 與 `>`（前後沒有空白也要認得）。每一段 fork 一個子行程，子行程裡 `dup2`、關掉其他 fd，再 `exec`；內建指令在管線裡或有重導向時也在子行程裡跑，shell 自己的 fd 不用換來換去。shell 關掉手上所有的 pipe 端，再 wait 每一個子行程。CAT.ELF 與 WC.ELF 沒有檔名時讀 fd 0。
    - `<`、`>>` 與背景執行 `&` 不在這一步；從鍵盤讀沒有檔尾，所以單獨打 `wc` 會一直等（Step 28 的 Ctrl+C 才停得掉）。
  - **常見錯誤**：shell 沒關自己那份寫端（`wc` 永遠等不到檔尾）；先 wait 第一段才啟動第二段（資料超過緩衝區就互等）；`dup2` 之後沒關原本的 fd；`dup2(fd, fd)` 把自己關掉；fork 之後參考計數沒加，子行程關掉就把父行程的那一端也關了；讀端關掉時沒叫醒正在等空位的寫端。
  - **驗收**：shell 打 `cat notes.txt | wc` 印 `30 335 1600`，和 `wc notes.txt` 一樣（1600 bytes 大於緩衝區，兩邊都睡過）；三段的 `cat notes.txt | cat | wc` 結果相同；`cat notes.txt > copy.txt` 之後 `wc copy.txt` 一樣是 1600 bytes；`echo hello disk > hello.txt` 照舊；`ls | wc` 證明內建指令也接得上；讀端先關時寫的人拿到 -32；全部結束後 heap、空頁框與空 cluster 都沒有少。
  - **決策（PR #27）**：主控台的讀寫從 `syscall.c` 搬到 `kernel/console.c`；主控台是一個靜態的 `struct file`，`refs` 永遠不到 0。pipe 的 `struct pipe` 只記兩端「還開著嗎」，有幾個人拿著由開檔物件的 `refs` 算（Step 26 的那一個），最後一個關掉才呼叫 `pipe_close`。`copy_to_user` 失敗時沒交出去的留在環裡。`spawn` 只繼承 0–2，`fork` 全部繼承。shell 一行最多 4 段，找不到的指令在子行程裡結束碼 127；單獨一個內建指令仍在 shell 自己裡面跑（`exit` 一定要這樣）。`run` 還是用 `spawnv`。自審補上：錯誤訊息走 fd 2（`eputs`）、寫 fd 1 失敗要回報（`out_error`）、`cat` 寫不出去就停、shell 與 echoline 讀到檔尾就結束（原本會空轉）。沒有收的意見：在管線裡放四個 `run` 會超過 8 個行程，印 `cannot run` 就好。
  - **驗收結果**：`cat notes.txt | wc` 與 `cat notes.txt|cat|wc` 都是 `30 335 1600`；`cat notes.txt > copy.txt` 之後 `wc copy.txt` 是 1600 bytes；`help | wc`、`ls | wc` 內建指令接得上；`cat nosuch.txt | wc` 錯誤訊息到螢幕、`wc` 印 `0 0 0`；讀的人先走，寫的人先拿到 512 再拿到 -32；`echo echo hi | shell` 裡面的 shell 讀到檔尾結束；PIPE.ELF 結束後頁框與 heap 不變。實驗：shell 不關寫端 → 卡住；先等第一段再啟動第二段 → 卡住；`pipe_close` 不叫醒 → 開機測試停住。

- [x] **PR #28 — signal 與 Ctrl+C**　`L`
  - **三大觀念**：①signal 是 kernel 塞給行程的「軟體中斷」：送的時候只記一個 pending 位元，等那個行程要回 ring 3 時才處理　②三種下場：預設（多半是結束）、忽略、呼叫使用者自己的函式（kernel 在使用者堆疊上擺一個框架，函式做完用 `sigreturn` 回到原本的地方）　③前景 process group：Ctrl+C 不是送給某一個 pid，而是送給「目前佔著鍵盤的那一組」，整條管線一起停、shell 自己不死
  - **設計**：
    - **送與收**：PCB 加 pending、每個 signal 的處理方式、`pgid`。`kill(pid, sig)`（20）只設位元並叫醒；檢查放在 `syscall_handler`、`irq_handler`、`isr_handler` 的結尾，而且只在要回 ring 3（`cs & 3 == 3`）時做，所以在 ring 3 死迴圈的程式下一個 tick 就會被處理。預設動作是行程自己走 `task_exit_with(128 + sig)`，fd 當場關掉；不用 `task_kill`，它只標成 zombie，pipe 的另一端會等到有人 wait 才發現。
    - **睡著的也叫得醒**：`read`、`sleep`、`wait`、pipe 的等待在醒來後先看 pending，有就回 `-EINTR` 4（pipe 已經寫了一部分就回那個數量）。mutex 的等待不能被打斷。
    - **Ctrl 要在 IRQ1 裡認**：現在修飾鍵只在 `keyboard_getchar` 被呼叫時才追蹤，而卡住的程式正好不讀鍵盤。所以 `keyboard_irq1` 自己記左右 Ctrl（0x1D 與 0xE0 0x1D），看到 Ctrl + C 就送 SIGINT 給前景那一組、那個按鍵不進緩衝區；判斷要排在「緩衝區滿了就丟」之前。
    - **自己的處理函式**：`signal(sig, fn)`（21）、`sigreturn`（22；返回用的那一小段放在 `ulib.h`，不在堆疊上放程式碼）。`sigreturn` 從使用者堆疊拿回 `regs`，cs、ss 與 eflags 不能照單全收。fork 繼承處理方式，`exec` 把函式改回預設。
    - **shell**：`setpgid`（23）與 `tcsetpgrp`（24）：每條管線一組，跑的時候設成前景，結束再換回 shell。shell 自己接 SIGINT，印一個新的提示字元。加 `kill <pid>`。
    - 先支援 SIGINT 2、SIGKILL 9（不能忽略、不能接）、SIGPIPE 13、SIGTERM 15。寫到沒人讀的 pipe 從 -32 變成預設被 SIGPIPE 結束。pid 0 與 kernel thread 不能送（`-EPERM` 1），沒有這個 pid 回 `-ESRCH` 3。沒有使用者帳號，所以任何程式都能 kill 別的程式。
  - **常見錯誤**：在 IRQ1 裡直接結束目標（結束掉的是剛好在跑的那一個）；還在 kernel 裡就跑使用者的處理函式；`sigreturn` 相信堆疊上的 cs 與 eflags（ring 3 可以把自己變成 ring 0、或關掉中斷）；Ctrl+C 之後忘了把前景換回 shell（之後按 Ctrl+C 送給已經不在的那一組）；子行程還沒 `setpgid` 就按下 Ctrl+C（父子兩邊都要設）；醒來沒看 pending 又睡回去。
  - **驗收**：死迴圈的程式按 Ctrl+C 後結束碼 130，shell 回到提示字元；沒有檔名的 `cat`（睡在讀鍵盤）與 `cat | wc` 整條也停得掉；在提示字元按 Ctrl+C 只換一行、shell 還是同一個 pid；接了 SIGINT 的程式跑完處理函式後從原本的地方繼續；`sigreturn` 帶假的 cs 不會進 ring 0；程式留下一個死迴圈的孤兒後結束，`ps` 看得到、`kill <pid>` 之後消失；`kill 0` 回 -1、不存在的 pid 回 -3；結束後空頁框與 heap 不變。
  - **決策（PR #28）**：實作在 `kernel/signal.c`。`signal(sig, fn, restorer)` 多一個參數：處理函式的返回位址（`ulib.h` 的 `sig_return`），kernel 不用知道它在哪裡。處理的時候同一個 signal 先擋著（`blocked`，存在框架裡，`sigreturn` 還原，SIGKILL 擋不了）。能打斷的等待是 `sleep_on_intr`，睡之前先看一次 pending。pid 0 建立的行程自己當一組的第一個。使用者的堆疊放不下或拿不回框架就結束，-1。`kill` 不收負的 pid。使用者程式連結加 `-n`，拿掉每個 ELF 開頭約 4 KB 的對齊空白（檔案系統只剩 25 個 cluster，放不下兩個新程式）。`qemu-check.sh` 的按鍵檔多了 `waitfor 文字`；Ctrl+C 的測試獨立成 `tests/signal.keys`、`tests/signal.expect`，CI 多一步。
  - **自審補上的**：Ctrl+C 時清掉鍵盤緩衝區（卡住時打的字原本會變成 shell 的下一行指令，測試先紅過）；shell 醒著的時候收到 Ctrl+C 也算數；fork 到改回 `SIG_DFL` 之間收到的不會不見；shell 排在別人的管線中間時不搶前景；框架裡的 kernel 堆疊位址先清成 0。
  - **驗收結果**：`loop`、沒有檔名的 `cat`、`cat | wc`、`sleep 30` 按 Ctrl+C 都停，`run loop` 印結束碼 130；左右 Ctrl 都認得；提示字元按 Ctrl+C 換一行，shell 還是 pid 69；處理函式做完回到原本的迴圈；`sleep`、`read`、`wait` 被打斷回 -4；假的 cs、IF、IOPL 都不收；孤兒 Ctrl+C 碰不到，`kill 76` 之後 `ps | wc` 少一行；`kill 0` 回 -1、不存在的 pid 回 -3；SIGNAL.ELF 結束後頁框與 heap 不變。實驗：在 IRQ1 直接結束 → pid 0 被結束、機器停住；不叫醒 → `sleep` 不醒；`sigreturn` 照單全收 → 使用者程式進了 ring 0；忘了換回前景 → 第二次 Ctrl+C 沒用。


## 階段八（選修：網路，從網卡到 ping）

> 2026-12-30 排定。階段七結束時，行程之間能合作了，但這台機器只跟自己說話。這個階段的目標是在 shell 裡打 `ping 10.0.2.2` 有回應，
> 最後讓 ring 3 的程式查得到 DNS。順序由下往上：kernel 先自己找到網卡（#29），收送得了封包（#30），用 IP 位址問得到 MAC 位址（#31），
> 有了 IP 與 ICMP 就能 ping（#32），再加上 UDP，程式就能跟名稱伺服器說話（#33）。TCP 比這五步加起來還大，不在這個階段（在階段十二）；DHCP 也不做，位址寫死。
>
> **對面是誰**：QEMU 的 user 網路（libslirp）。不用 root、不用設定，`make run` 現在就已經插著一張 e1000 網卡（pc 機型的預設；第 1 章的開機紀錄裡 iPXE 印的 `82540em on 0000:00:03.0` 就是它）。
> 裡面有一個虛擬閘道 10.0.2.2 和一個 DNS 10.0.2.3，客機照慣例用 10.0.2.15。以下是讀 QEMU 8.2.2 與 libslirp 4.7.0（CI 用的 Ubuntu 24.04 那兩版）原始碼得到的；Step 30–33 都用這個 kernel 實跑過，沒有一條是錯的（CI 不測外面的位址；外面的名字在開發用的機器上只試到「有回答回來」，那個環境查不到外面的名字）：
> - 10.0.2.2 與 10.0.2.3 會自己回答 ARP 與 ping，不碰主機的網路，所以 CI 測得到。這個網段的其他位址（例如 10.0.2.99）沒有人回答，正好拿來測逾時。
> - ping 外面的位址要主機准許（Linux 的 `ping_group_range`），CI 不測。
> - 送到 10.0.2.2 某個 UDP port 的封包，會轉到主機 127.0.0.1 的同一個 port；10.0.2.3 只收 port 53，轉給主機自己的 DNS。
> - 網卡打開接收（寫 RCTL）之後的 1 秒內，QEMU 先不交封包、排著等。所以開機後第一個回覆可能晚 1 秒，逾時要給得比這個長。
>
> **每一步怎麼無頭驗證**：序列埠的輸出之外，再加一份證據：QEMU 的 `-object filter-dump` 把線上的每個封包存成 pcap，主機上的小腳本（新的 `scripts/pcap-check.py`，只用標準函式庫）檢查，
> 和 Step 22 的 `disk-check.py` 同一個想法：不要只聽 kernel 自己說有送出去。`qemu-check.sh` 要能多帶 QEMU 參數。
>
> 開工時的餘裕（2026-12-30 用替身工具鏈在 main a003568 量的）：kernel 72232 / 98304 bytes，剩約 25 KB；檔案系統 249 個 cluster 用了 109、空 140，根目錄 64 項也夠。
> 階段七長了約 21 KB，所以這個階段可能剛好放得下，也可能在最後一兩步超過。超過時照 Step 26 的做法把 `KERNEL_SECTORS` 從 192 調到 256：`FS_LBA` 與 `SCRATCH_LBA` 會跟著移到 257 與 513，
> boot.expect 裡的 193、449、450 要改；載入的結尾在 0x27E00，加上 .bss 離 0x80000 還很遠。之後的階段一定會用到這一招。
>
> system call 號碼從 25 接著編，是預定的，實作時以 `syscall_nr.h` 為準。新的自我測試一律排在現有的之後、啟動 shell 之前，前面的 pid 才不會全部移位；但 shell 的 pid、`ps`、`mem` 與 `ls` 的數字還是會變，每一步都要先改 boot.expect、reboot.expect 與 signal.*。

- [x] **PR #29 — PCI 掃描：讓 kernel 自己找到網卡**　`M`
  - **三大觀念**：①PCI 的設定空間：每個裝置用「匯流排、裝置、功能」三個號碼定址，各有 256 bytes 的設定空間，用 I/O port 0xCF8 寫位址、0xCFC 讀寫資料　②BAR：裝置的暫存器放在哪個實體位址，不是寫死的，BIOS 開機時配好寫在這裡，驅動來讀　③vendor id 讀到 0xFFFF 就是那個位置沒有裝置：掃描就是每一格都問一次
  - **設計**：
    - `io.h` 加 `inl`、`outl`（現在只有 8 位元的，和搬硬碟資料的 `insw`、`outsw`）。新檔 `kernel/pci.c`：讀寫設定空間的一個 32 位元字、掃描、`pci_find(vendor, device)`。只掃匯流排 0 的 32 個裝置；標頭類型的 bit 7 是 1 才看功能 1–7。QEMU 的 pc 機型只有這一條匯流排，PCI bridge 後面的不找。
    - 每個裝置印一行：位置、vendor:device、類別、中斷線；網卡再印 BAR0 與大小。
    - 選 **e1000（82540EM，8086:100E）**：它是 QEMU pc 機型的預設網卡、Intel 有完整的公開手冊，而且它的描述符環是之後各種網卡的共同樣子。RTL8139 比較簡單，但收封包用的是一整塊位元組環，學到的東西比較不通用；virtio-net 只存在於虛擬機。
    - Makefile 與 qemu-check.sh 明講 `-netdev user,id=net0 -device e1000,netdev=net0`，不靠預設值（q35 機型的預設就換成 e1000e 了）；`id` 之後給 filter-dump 用。
  - **常見錯誤**：位址忘了 bit 31（enable）；位移沒有對齊 4；多功能的裝置只看功能 0（QEMU 的硬碟控制器就在 00:01.1）；BAR 的低 4 位是旗標，沒去掉就當成位址用；命令暫存器用 32 位元寫回去，連帶把上半部的狀態位元（寫 1 清除）也清了；把 BAR 當成能直接用的指標（分頁開著，沒映射就 #PF，下一步才映射）。
  - **驗收**：開機印出裝置清單，裡面有 `00:03.0 8086:100e`、BAR0 是記憶體、中斷線 11；和 QEMU monitor 的 `info pci` 對得上（按鍵檔裡下這個指令，它的輸出在 monitor 的紀錄檔）。用 `-nic none` 開機：印出沒有網卡，其他測試照過，shell 照常。
  - **決策（PR #29）**：比對 `info pci` 做成 `scripts/pci-check.py`，CI 每次都跑：裝置、編號、中斷線、BAR0 的起點與結尾都要一樣。`qemu-check.sh` 加 `-n user|none`（不是任意參數）。中斷腳是 0 的裝置不印中斷線。BAR 的大小用「寫全 1 讀回來」量，量的時候關掉記憶體回應、關中斷，做完檢查 BAR 與命令暫存器和原本一樣。`tests/boot.keys` 最後加 `quit`，按完就結束，不等到逾時。
  - **驗收結果（PR #29）**：六個裝置，`00:03.0 8086:100e class 02.00 network, IRQ 11`，BAR0 `0xfeb80000 - 0xfeb9ffff`、128 KB，和 `info pci` 一致；`-n none` 開得了機。命令暫存器讀到 0x0103：實跑確認 SeaBIOS 開了記憶體、沒開 bus master。實驗：忘了 bit 31 → 一個裝置都沒有，而 kernel 自己的檢查照樣 PASS（擋下來的是期望檔）；只看功能 0 → 少 00:01.1 與 00:01.3，由 pci-check 抓到；BAR0 直接當指標 → `#PF at 0xfeb80000`。payload 74440 bytes（替身），比 Step 28 多約 2.2 KB。
  - **補審（2026-12-30，合併之後）**：表從 32 格改成 256 格：功能一多，後面的網卡就悄悄不見。自我測試不再認定 00:1f.0 是空的（Intel 的晶片組常把 ISA 橋接器放在那裡）。CI 多一次 `-n crowded` 的開機。`tests/boot.keys` 的結尾改用 `waitfor`：主機一忙，`quit` 會比 shell 的輸出早到。

- [x] **PR #30 — e1000 驅動：用 DMA 與中斷收送封包**　`L`（不可分割：只會送不會收，沒有東西可以驗證）
  - **三大觀念**：①MMIO：暫存器出現在實體位址上，用一般的讀寫指令存取，但不能被快取、也不能被編譯器省掉　②DMA 描述符環：驅動和網卡共用記憶體裡的一個陣列，網卡推 head、驅動推 tail，描述符裡的 DD 位元說「這一格做完了」；裡面寫的都是**實體**位址　③電位觸發的中斷：網卡把線一直拉著，直到驅動讀了 ICR；沒讀就送 EOI，會馬上再進來一次
  - **設計**：
    - **映射**：BAR0 的 128 KB 映射到 0xF0000000 起（heap 在 0xE0000000–0xE0400000，後面空著），`paging.h` 加一個不快取的旗標（PCD，bit 4）。kernel 區新的 page table 會由 `share_kernel_pde` 補進每個行程的那一份，system call 裡也碰得到網卡。
    - **初始化**：PCI 命令暫存器打開記憶體空間與 bus master（SeaBIOS 會開前者，不開後者）→ 重置 → 關掉全部中斷 → 從 RAL/RAH 讀 MAC → 清多播表 → 架兩個環 → 打開接收（收廣播、緩衝區 2048 bytes、不要把結尾 4 bytes 的 CRC 也交進來）與傳送 → 打開中斷 → `irq_set_handler`（線號用 PCI 設定空間讀到的，不寫死 11）。
    - **記憶體**：環與緩衝區向 `pmm_alloc_frame` 要（4 MB 以內，實體位址就是虛擬位址），不能用 `kmalloc`：heap 的虛擬位址不是實體位址，相鄰的兩頁在實體上也不一定相鄰。接收 32 格、傳送 8 格（環的長度要是 128 bytes 的倍數，也就是 8 格的倍數；起點對齊 16 bytes），每格一個 2048 bytes 的緩衝區，共 21 個頁框。
    - **收**：head 等於 tail 表示「沒有空的格子給網卡」，所以永遠留一格不交出去：一開始 tail 指到最後一格。讀完一格，清掉狀態、tail 往前推。
    - **中斷**：handler 只讀 ICR、叫醒睡在接收佇列上的人（Step 25 的 wait queue），不在裡面處理封包。
    - 系統忙的時候會掉封包：等硬碟時中斷是關的，32 格收滿就丟。網路本來就允許這樣，計數器記下來。
  - **常見錯誤**：忘了開 bus master（暫存器都正常，就是一個封包都收不到）；描述符裡填了虛擬位址；描述符還沒寫好就推 tail（C 的寫入順序要靠 volatile 或 barrier）；一開始 tail 等於 head，網卡以為沒有空格；handler 沒讀 ICR（中斷停不下來，機器像當掉一樣）；掛了 handler 才發現從 PIC 也要 EOI（`irq.c` 已經處理，但這是第一個真的用到 IRQ 8–15 的裝置）；第一個回覆等不到 1 秒就說失敗。
  - **驗收**：印出 MAC `52:54:00:12:34:56`；送一個寫死的 42 bytes 封包（問 10.0.2.2 是誰的 ARP，每個 byte 下一步才解釋），收到 64 bytes 的回覆並印出開頭；pcap 裡兩個都有；收的 kernel thread 等待時狀態是 blocked，由中斷叫醒；連續來回 100 次（比環長），一個都不少，環繞過頭沒事；結束後 `mem` 少的頁框剛好是環、緩衝區與一張 page table。
  - **決策（PR #30）**：收的介面是 `e1000_poll(fn)`：環裡的封包一個一個交給 `fn`，不另外抄一份。環裡的整批處理完才推一次 tail（見下面）。兩個環都留一格，傳送環也是（自審：連送 8 個會讓 tail 等於 head，真的網卡會從此送不出去，QEMU 看不出來）。中斷線是 0、或已經有人用就放棄這張卡；重置超過 0.1 秒沒做完也放棄；bus master 在重置之後才打開。測試的封包用網卡真正的 MAC，只認 ARP 的回覆。`qemu-check.sh -p` 存 pcap，`pcap-check.py` 檢查；pmm-high 的測試改成 shell 出現就結束。
  - **驗收結果（PR #30）**：101 組一問一答，線上 202 個封包；22 個頁框。**實測確認**：寫 RCTL 之後第一個回覆等了 980–990 ms，之後 100 次共約 500 ms；回覆是 64 bytes。**和原本寫的不同**：環滿的時候 QEMU 不會馬上丟，先在外面排隊；下一次推 tail 時把排著的全部拿來試，放不下的才丟。所以一格一格還會掉封包（60 個掉 28 個），整批還一個都不掉。實驗：不開 bus master → 線上 0 個封包；tail 等於 head → 什麼都收不到；不清 DD → poll 跳不出來；不讀 ICR → 幾十萬次中斷、機器走不動。payload 78536 bytes（替身），比 Step 29 多 4096 bytes。
  - **補審（2026-12-30，合併之後）**：BAR0 沒有位址就放棄這張卡，不然暫存器會寫到實體位址 0 開始的記憶體。關掉 bus master 移到第一件事：原本只是「重置之後才打開」，從網路開機、之前就開著的話沒有關。`e1000.h` 的格數寫清楚是 7 與 31。真的網卡重置後讀 MAC 要等多久，記在前面的「待辦」。

- [x] **PR #31 — Ethernet 與 ARP：用 IP 位址問出 MAC 位址**　`M–L`
  - **三大觀念**：①Ethernet 的 14 bytes 標頭：給誰、誰送的、裡面是什麼；全 1 的位址是廣播　②ARP：IP 位址是人配的，網卡只認 MAC，所以要先大聲問一次「10.0.2.2 是誰」，把答案記下來　③byte 順序：網路上是高位元組在前，x86 相反，每一個超過 1 byte 的欄位都要換
  - **設計**：
    - `kernel/net.h` 放 packed 的標頭與 `htons`、`htonl`；位址寫死（本機 10.0.2.15、遮罩 /24、閘道 10.0.2.2、DNS 10.0.2.3）。
    - **netd**：一個 kernel thread，沒有封包就睡在接收佇列上，醒來一次處理完環裡所有的封包，依 EtherType 分給 ARP 或（下一步的）IP。它開著中斷跑，system call 關著中斷跑，所以兩邊共用的表都要在 `irq_save` 裡改。它會一直出現在 `ps` 裡。
    - **睡著但有期限**：這是現在缺的東西。`sleep_on` 只能等人叫醒；`task_sleep` 只等時間，睡的是另一條 queue，而一個 task 一次只能睡在一條上。`wait.c` 加 `sleep_on_timeout(q, ticks)`：PCB 記下期限，`sched_tick` 改成看每一個有期限的 task，不只看 `sleepers`。這一步的 ARP、之後的 ping 與 DNS 都要用。
    - **ARP 表**：8 格，每格是空的、問了還沒回、或已經有答案。`arp_resolve(ip, mac)`：表裡有就直接回；沒有就送出廣播、睡著等，1 秒沒回再問，三次都沒有回 `-EHOSTUNREACH` 113。別人問我們的 MAC 時要回答，順便記下他的。
  - **常見錯誤**：送出去之後才去睡，中間沒有關中斷（QEMU 在寫 tail 的那一刻就把封包送完了，回覆可能比 `sleep_on` 還早到：Step 25 的 lost wakeup）；忘了 `htons`，EtherType 變成 0x0608；標頭的結構沒有 packed；**netd 自己呼叫 `arp_resolve`**（它在等的回覆只有它自己收得到，每次都逾時）；相信封包裡寫的長度、沒跟實際收到的比；逾時後沒把那一格還原，之後永遠是「問了還沒回」。
  - **驗收**：`10.0.2.2 is at 52:55:0a:00:02:02`、10.0.2.3 是 `…:02:03`；再問一次同一個位址，不送新的封包（pcap 裡只有一次詢問）；問 10.0.2.99：三次之後回 -113，等的時候是 blocked，換進來的次數很少；塞進太短的、不認得類型的、長度對不上的封包，都丟掉並計數，不影響後面的；`sleep_on_timeout` 被叫醒與時間到兩條路都測。
  - **決策（PR #31）**：等待的介面改成 `sleep_on_until(q, tick)`，收的是「到哪一個 tick」：等的條件寫在 while 裡，收「再等多久」的話每醒來一次就重新算起。`task_sleep` 改用它，`sleepers` 的特別檢查拿掉。答案 60 秒過期（原本沒寫）。只收正在問的回答；別人主動問我們時，同一個網段、有空格子才記，不趕走別人（自審：不然寄一個封包就能把閘道換掉）。沒送出去的詢問不算問過。`net_input` 直接用網卡說的長度。
  - **驗收結果（PR #31）**：10.0.2.2、10.0.2.3 各問一次；10.0.2.99 兩個 task 同時問，0、1、2 秒各一個封包，3 秒後兩個都是 -113；pcap 共 210 個封包，由 pcap-check 核對次數與間隔。**和原本寫的不同**：逾時沒還原那一格，不會變成「永遠不再問」（下次該問的時間記在格子裡），害處是它會一直收別人寄來的回答。實驗：忘了 htons → 類型 0608，兩個位址都 -113；沒有 packed → 封包 46 bytes，補的空格裡還帶出堆疊的內容；問完到睡著之間開一下中斷 → 0 ms 變 1000 ms；netd 自己呼叫 `arp_resolve` → 回答在線上，它說沒有人回答。payload 84776 bytes（替身），比 Step 30 多約 6.2 KB。
  - **補審（2026-12-30，合併之後）**：上面說的「寄一個封包就能把閘道換掉」只擋了一半：假的**回答**不收，假的**問題**照樣換得掉。現在還沒過期的答案，不會因為有人自稱是那個位址就改。對方真的換了網卡，最多要等 60 秒：過期的那一格，回他的時候會順便重新問。表滿的時候先丟過期的與沒有人回答的，再丟最久沒用的。

- [x] **PR #32 — IP 與 ICMP：在 shell 裡打 ping**　`L`（階段八的目標 🎯）
  - **三大觀念**：①IP 標頭與檢查和：每 16 位元相加、進位加回來、取反，收的人整段再加一次要剛好全 1　②路由：目的地在同一個網段就直接找它，不在就找閘道；換的是 Ethernet 標頭的 MAC，IP 標頭的目的地不變　③ping 就是 ICMP 的 echo：對方把內容原封不動送回來，靠識別碼與序號知道是誰的、第幾個
  - **設計**：
    - `kernel/ip.c`、`kernel/icmp.c`。不做分片：送出去的都放得進一個封包，收到分片的就丟。TTL 64。收進來先查版本、標頭長度、總長度、檢查和，再看是不是給自己的。
    - **socket 是一種 fd**：`socket(kind, timeout_ms)`（25）與 `connect(fd, ip, port)`（26），收送直接用 `read` 與 `write`，一次一個封包；所以 `close`、`fork`、結束時自動關掉都不用重寫。照 Linux 的 ping socket：程式寫 ICMP 標頭與內容，kernel 填識別碼與檢查和。時間到回 `-ETIMEDOUT` 110，Ctrl+C 回 `-EINTR`。原本的計畫是 socket 到 #33 才出現；但 ping 是 ring 3 的程式，這一步就需要一扇門，與其加一個只給 ping 用、下一步就丟掉的 system call，不如先把門做好。
    - `file.c` 現在把「不是 FAT 檔案」都當成 pipe（讀、寫、關閉三處），要改成照種類分派。
    - 每個 socket 一條接收佇列，最多放 4 個，滿了就丟新的。netd 放進去、叫醒；`read` 拿走。
    - **PING.ELF**：`ping 位址` 送 4 次、每次隔 1 秒，印序號與時間，最後印收到幾個。計時器一格 10 ms，回覆比一格快就印 `<10 ms`，不編一個更精確的數字。
    - 送給自己的位址不經過網卡，直接交給接收的那一段：在 user 網路裡沒有人會主動 ping 我們，這是測「別人 ping 我、我會回答」的唯一辦法。
  - **常見錯誤**：算檢查和時欄位沒先清 0；檢查和的 byte 順序換了兩次（照記憶體裡的順序相加、照原樣放回去就對了）；目的地在外面時對著它送 ARP（沒有人會回答，應該問閘道）；IP 的總長度沒看，把 Ethernet 補滿 60 bytes 的 0 也當成內容；只比序號、沒比識別碼，兩個 ping 一起跑就拿到對方的；關掉 socket 時佇列裡還有封包沒還（heap 越來越少）；`file_close` 把 socket 當成 pipe 關。
  - **驗收**：shell 打 `ping 10.0.2.2`，4 個都有回應；`ping 10.0.2.15`（自己）也是；`ping 10.0.2.99` 印出連不到；`ping` 到一半按 Ctrl+C 停得掉、結束碼 130；兩個 ping 同時跑，各收各的；檢查和錯的、分片的、別人的封包都丟掉並計數；pcap-check 重算每一個 IP 與 ICMP 檢查和，詢問與回覆的識別碼、序號、內容成對；結束後 heap 與頁框不變。
  - **決策（PR #32）**：`ip_send`（會睡，system call 用）與 `ip_reply`（只查表，netd 用）分開，netd 才不會去等只有它收得到的 ARP。程式只准送 echo 的問題（type 8），識別碼由 kernel 發；ping 的 socket 不看 port。`timeout_ms` 是 0 表示一直等。不是「一台機器」的位址（0、127、多播、廣播）在 `connect` 就回 -22。收下的條件是種類、識別碼、對方都對。ping 問不到 MAC 就直接結束，不等四次。shell 裡的 ping 另外開一次機測（`tests/ping.*`），不加長 boot 的那一次。
  - **驗收結果（PR #32）**：ping 閘道、DNS、自己都是四問四答；.99 印出連不到；兩個 ping 用管線同時跑，pcap 裡兩個識別碼交錯，各四問四答；Ctrl+C 結束碼 130；`SOCK.ELF` 結束後 heap 與頁框不變。**和原本寫的不同**：沒有 `-n`、次數等參數；ICMP 的「連不到」只計數，不交給 socket。實驗：檢查和沒先清 0 → 40 次裡還有 4 次成功（那一格剛好是 0）；外面的位址直接問 ARP → -113；用收到的長度而不是標頭寫的 → 5 bytes 的問題回了 18 bytes，檢查和照樣對；不看識別碼 → 兩個 socket 拿到對方的；close 沒清佇列 → 功能全對、記憶體少了。沒有查證的：ping 外面的位址（要看主機准不准）。payload 91176 bytes（替身），比 Step 31 多 6.4 KB，離 98304 還有約 7 KB。
  - **補審（2026-12-30，合併之後）**：不知道 MAC 的人 ping 我們，原本每一次都不回。現在 `arp_lookup` 查不到會送一個詢問就走（不等、一秒最多一次、不趕走還有用的格子），下一個 ping 就回得了；表裡 8 格都是還沒過期的答案時照樣不回。`read` 0 bytes 不再丟掉一個封包。ping 遇到網卡忙不再整個放棄，遲到的回應內容對就算收到，每一次最多等一秒。

- [x] **PR #33 — UDP 與 socket：讓 ring 3 的程式查得到 DNS**　`M–L`
  - **三大觀念**：①port：同一台機器上，封包要交給哪一個行程　②UDP 不保證送到，也不保證順序：要不要重送、等多久，是程式自己的事　③DNS 就是一問一答的兩個 UDP 封包，名字用「長度＋字」一段一段寫，回覆裡用指標省掉重複的名字
  - **設計**：
    - `socket` 多一種：UDP。`connect` 記住對方，並從 49152 起配一個沒人用的本機 port；一次 `write` 就是一個封包（最多 1472 bytes，超過回 `-EMSGSIZE` 90），一次 `read` 拿一個，緩衝區太小的話剩下的丟掉。只收 `connect` 的那個對方送來的。沒有 `bind`、沒有當伺服器。
    - 檢查和要連同一段假的標頭（兩邊的 IP 位址、協定、長度）一起算；算出來是 0 要送 0xFFFF，因為 0 的意思是「沒算」。
    - **查名字在 ring 3 做**：`user/dns.c`（和 malloc.c 一樣，要用的程式多連一個 .o）的 `resolve(name, &ip)`：送出詢問、等 2 秒、重送、最多三次；只收識別碼對得上的。HOST.ELF 印出查到的位址；PING.ELF 的參數改成名字也行。
    - **CI 不靠外面的網路**：主機上跑一個幾十行的 Python 假 DNS（`scripts/dns-stub.py`，聽 127.0.0.1），程式向 10.0.2.2 的那個 port 問，libslirp 會轉過去。它會故意不回第一次、回 CNAME 加 A、回沒有這個名字、回壞掉的封包。真的 10.0.2.3 留給人手動試。
  - **常見錯誤**：檢查和漏了假的標頭；指標沒有限制跳幾次，壞掉的回覆讓程式繞圈；沒查長度就照回覆裡的數字往後讀；把第一筆答案當成位址（常常是 CNAME，A 在後面）；不比對識別碼與來源，收下別人塞的答案；兩個 socket 配到同一個本機 port；重送時換了識別碼，結果第一次的回覆晚到就不認得。
  - **驗收**：`host` 對著假 DNS：CNAME 加 A 查到正確的位址；第一次不回，重送後成功；不存在的名字印出找不到；指標繞圈與被切斷的回覆都印錯誤、不會卡住；三次都沒回就說逾時；兩個行程同時查不同的名字，各拿到自己的；pcap-check 驗 UDP 檢查和；結束後 heap 與頁框不變。手動：有網路的機器上 `host example.com` 用 10.0.2.3 查得到。
  - **決策（PR #33）**：問哪一台 DNS 寫在根目錄的 `DNS.TXT`（「位址 port」，像 `/etc/resolv.conf`），沒有就用 10.0.2.3:53；所以 `host` 與 `ping` 不用多一個參數，測試也只要先 `echo 10.0.2.2 10053 > dns.txt`。`host` 可以給好幾個名字，一個名字一個行程同時問。`dns-stub.py` 後面接要跑的指令，指令結束它就結束，不會留下背景程序；除了原本排的，還多了 CNAME 排在後面、本名繞圈、識別碼不對、問題不對、太長（TC）。`connect` 的 port 是 0 就回 -22。`scripts/mem-check.py` 比前後兩次 `mem` 用掉的記憶體（空頁框加 heap 頁、heap 用掉的 bytes）；一開始是比印出來的數字，合併後 main 紅了一次才發現 heap 長到幾頁要看機器快慢。沒有做 `KERNEL_SECTORS` 192 → 256：放得下。
  - **驗收結果（PR #33）**：`tests/dns.*` 全部查得到該得到的結果；重送的識別碼與 port 都沒換；三個行程同時查，慢的不擋快的；前後的頁框與 heap 一樣。**審查找到、已修**：同一個行程問第二個名字時，種類與類別的高位 byte 是上一個名字留下的字（假 DNS 不看，所以測試過；現在 pcap-check 會看）；`udp_selftest` 的長度檢查其實是被檢查和擋下的。實驗：漏了假的標頭 → 自己送自己照樣對，QEMU 全部丟掉；第一筆答案當位址 → 4.114.101.97（就是「4rea」）；指標沒有上限 → 程式停住，Ctrl+C 救得回來；重送換識別碼 → 晚到的回答不認得，逾時。**沒有查證的**：`host example.com` 經過 10.0.2.3 有回答回來，但開發用的機器查不到外面的名字（主機自己查也一樣），所以得到的是「沒有這個名字」；查得到位址的那一種要在有網路的機器上試。payload 93544 bytes（替身），比 Step 32 多 2.3 KB；階段八一共長了約 21 KB，離 98304 剩 4.6 KB，**階段九的第一步就要調大 `KERNEL_SECTORS`**。
  - **補審（2026-12-30，合併之後）**：只有數字和點的不是名字，不拿去問 DNS（`ping 10.0.2.256` 原本要等名稱伺服器回答才說沒有）。`host` 的錯誤訊息整行一次寫，寫不出去時結束碼是 1。網卡忙不算問過一次；每次等的 2 秒從送出去算起。CNAME 的名字要剛好用完它自己說的長度，類別不是 IN 的不看。等不到的情況用 `make user-test` 在主機上配假的 kernel 測。


## 階段九（選修：虛擬記憶體進階）

> 2026-12-30 排定，同一天開工。目標是讓「程式看到的記憶體」和「真的用掉的記憶體」分開：用到才配頁（#34），檔案也能當記憶體用（#35），頁框不夠時先搬到硬碟上（#36）。
> 現在的 kernel 是相反的：`sbrk` 當場配好每一頁，堆疊固定一頁，載入程式時整個檔案讀進來，頁框用完就回 -12。
> 三步都接在 Step 26 後面：copy-on-write 已經證明「#PF 不一定是錯，修好再回去重做」，這裡是把同一招用到底。
>
> **排在網路之後，但不靠網路**：這三步不需要階段八的任何東西，想先做也可以，只有 system call 的號碼、`KERNEL_SECTORS`（多半這時要調大）與測試裡的 pid 會跟著變。#34–#36 的順序不能換。
> 號碼、大小與印出來的字開工時再定；下面寫死的是現在的程式碼就看得到的限制。

- [x] **PR #34 — 用到才配頁：需求分頁與會長的堆疊**　`M–L`
  - **三大觀念**：①VMA：kernel 記下「這一段位址是這個程式的、可不可以寫」，和「這一頁現在有沒有頁框」是兩件事　②#PF 時先查 VMA：在裡面就配一頁清 0、回去重做；不在裡面才是程式的錯　③答應出去的可以比真的配的多：要不要多、多到哪裡，是一個決定
  - **設計**：
    - PCB 放一張固定大小的 VMA 表（起點、終點、旗標）：每個 ELF 段一格、heap 一格、堆疊一格。`sbrk` 只把 heap 那一格的終點往上推。ELF 的段這一步還是一次讀完，下一步才改。
    - **`fault_in(virt, write)`**：配一頁、清 0、映射。和 `cow_break` 一樣有兩個地方要呼叫：`page_fault`，以及 `user_range_ok`（`read` 的目的地可能是一頁還沒碰過的 heap，kernel 要先替它配好）。
    - **堆疊**：最多 64 KB，用到才配。堆疊下面空的那一段也要加大：現在只空一頁，做影片時實測過，一個 9000 bytes 的區域陣列會直接跳過去、寫進 heap。`USER_HEAP_LIMIT` 要跟著往下移。
    - **不多答應**：kernel 記「答應了還沒配」的總頁數，`sbrk` 與 `fork` 會讓它超過空頁框時就回 -12，和現在一樣。這樣不會有「sbrk 成功了，寫的時候卻被結束」，Step 24 那個「剩 5 個頁框」的測試也不用改。Linux 預設會多答應，代價是真的不夠時要挑一個行程結束。
  - **常見錯誤**：先配頁、後查 VMA（野指標變成合法的）；新的頁沒清 0；`user_range_ok` 沒跟著改，第一次 `read` 進剛 `sbrk` 的空間拿到 -14；每次配頁都印一行 `#PF at …`；`fork` 沒抄 VMA 表，子行程一碰 heap 就被結束；行程結束沒把答應的數量還回去，之後 `sbrk` 越來越容易失敗。
  - **驗收**：`sbrk(3.5 MB)` 之後空頁框一個都沒少，寫其中三頁剛好少三個；讀沒寫過的頁全是 0；`read` 進沒碰過的頁成功；用掉 40 KB 堆疊的遞迴跑得完，沒有終點的遞迴只結束那個程式；9000 bytes 的陣列不再蓋到 heap；HEAP.ELF 與 FORK.ELF 原本的測試一行都不改就通過；結束後頁框與答應的數量都回到原本。
  - **決策（PR #89）**：VMA 表不放在 PCB，放在自己的一塊 `struct vm`（page directory 加這張表），PCB 與行程表各有一個指標：行程結束後 PCB 先被 `reap` 回收，位址空間要等 `process_wait` 才拆，拆的時候還要照表算沒用到的承諾。函式叫 `vm_fault`，不叫 `fault_in`。算不算「答應過」只看這一頁在不在可寫的段裡：`fork` 把全部可寫的頁再答應一份，COW 的複製算兌現，所以複製也不會失敗。承諾對 kernel 自己也有效：`pmm_alloc_frame` 不會拿走答應過的，另外固定留 32 個給 page table（取代原本「4 MB 以下留 32 個」的算法，結果一樣）。堆疊與 heap 之間空 64 KB。兩個 ELF 段共用一頁的檔案改成不收（權限與帳都是一頁算一次；自己連出來的每一段都從新的一頁開始）。`KERNEL_SECTORS` 192 → 256。`sysinfo` 與 `mem` 多一個「答應了幾頁」。
  - **驗收結果（PR #89）**：上面每一項都有測試（`user/vm.c` 與 `kernel.c` 的 `promise_ok`），HEAP.ELF、FORK.ELF 沒有改。剩 37 個頁框時：要 10 頁 -12、要 5 頁答應、`fork` 不行、kernel 自己拿 32 個就停、5 頁照樣寫得進去、最後剩 0 個。實驗：不查 VMA 就配頁 → 野指標讀到 0、無底的遞迴寫穿 heap 直到撞到 text；只改 #PF → 剛 `sbrk` 的緩衝區 `read` 回 -14；堆疊換回一頁、空一頁 → 9000 bytes 的陣列寫進 heap；什麼都答應 → 8 MB 的機器上第二個行程寫到一半被結束。**踩到的**：替身工具鏈（Ubuntu 的 gcc）預設開著 `-fstack-clash-protection`，配大陣列時會自己一頁一頁先碰，所以「跳過空隙」在替身上重現不了；`scripts/host-toolchain.sh` 把它關掉，和真的 cross-compiler 一樣。**自審抓到的**（修掉並補了測試）：載入到一半失敗時 text 的頁還是可寫的，照 PTE 數「還回來幾頁」會多算，承諾只增不減，改成照 VMA 表數；`user_range_ok` 現在會花頁框，`sock_read` 拿 1 MB 的緩衝區就配掉 256 頁，改成最多檢查一個封包的長度。測試用的 SHARE.ELF（兩段共用一頁）由 `badelf.py share` 產生。payload 96168 bytes（替身），上限 131072。

- [x] **PR #35 — mmap：把檔案當記憶體，也讓行程共用記憶體**　`L`
  - **三大觀念**：①同一個 #PF 可以有不同的來源：清 0 的頁、檔案的某一段、或別的行程也在用的頁；VMA 說是哪一種　②載入程式其實就是 mmap：把 ELF 的段對到檔案，跑到哪裡讀到哪裡　③私有與共用：私有的寫了只有自己看得到（copy-on-write），共用的兩邊看到同一份
  - **設計**：
    - `mmap(fd, len, flags)` 與 `munmap(addr)`，位址由 kernel 從 0x50000000 起挑，一次拿掉一整段。三種：匿名私有、匿名共用（`fork` 之後父子看到同一份，pipe 之外第二種合作的方法）、檔案私有。寫回檔案的共用映射不做：那要有 page cache。
    - VMA 握著 `struct file` 的一份參考，所以 `close(fd)` 之後映射還在，`unlink` 照舊回 `-EBUSY`。
    - 載入改成替每個 PT_LOAD 段登記一格檔案 VMA，只讀標頭。`elf_load` 第二趟「關中斷、切 CR3、讀整個檔案」就不需要了，一個程式最多 64 頁的限制也跟著消失。使用者程式連結時加了 `-n`，段在檔案裡沒有對齊 4 KB；這裡是用讀的、不是直接映射檔案的頁，所以沒關係。
    - **鎖要先整理**：`file_read` 拿著 `fat_lock` 呼叫 `copy_to_user`。目的地如果是一頁還沒讀進來的檔案映射，#PF 又要拿同一把鎖，`mutex_lock` 會印 `locked twice by the same task` 停機。改成只在「硬碟 ↔ kernel 緩衝區」那一段拿鎖，搬給使用者時已經放掉；同一個 fd 的位移仍要保證一次讀寫不被插隊。
    - 從這一步起，碰使用者的記憶體可能會睡（等 `fat_lock`）。`pipe_read` 這類「抄到一半」的地方，要先把整段頁準備好，再看環裡有什麼。
  - **常見錯誤**：共用的匿名頁沒在 `fork` 之前配好，父子各配一頁，誰也看不到誰；共用的頁也被標成 COW；檔案最後一頁超過檔尾的部分沒清 0；.bss 和 data 在同一頁時，清 0 蓋掉 data；拿著 `fat_lock` 碰使用者的記憶體；`munmap` 沒清 TLB；`exec` 沒把舊程式的檔案參考還回去，那個檔案永遠刪不掉。
  - **驗收**：`mmap` NOTES.TXT 後直接讀，內容和 `read` 的一樣，只碰一頁就只讀一頁（數 `disk_read` 的次數）；寫私有映射，檔案不變；父子用匿名共用頁傳一個數字；`read` 進檔案映射的頁不會停機（先用現在的鎖確認會紅）；關掉 fd 之後照樣讀得到，刪檔回 -16，結束之後刪得掉；SHELL.ELF 啟動時讀的磁區比現在少；頁框、heap 與開檔計數都回到原本。
  - **決策（PR #92）**：VMA 多四欄 `file`、`data`、`data_end`、`off`：[data, data_end) 是檔案的，其他是 0，所以 .data 與 .bss 同一頁、檔尾之後都不用特例。檔案的頁先讀進 kernel 的 `load_buf`（自己一把 `load_lock`），再配頁框、填進去：讀失敗或睡著的時候，沒有「配了但內容不對」的頁。每個開檔物件多一把 `pos` 鎖，一次 `read`／`write` 從頭拿到尾，`fat_lock` 縮到只包住硬碟與 kernel 緩衝區；順序 `pos` → `load_lock` → `fat_lock`。不同的 fd 之間，一次 `read` 不再保證看不到別人寫到一半（Linux 也不保證）。承諾改成每一段都算，text 也是（用到才讀，要用時不能說沒有頁框）；`fork` 只替私有的頁與還沒配的頁答應。`mmap` 當場配好 page table，不然 256 MB 的機器會答應了卻給不出來。正在執行的檔案不准寫（-16），不准刪。行程一結束就放開對到的檔案，不等 `wait`。`sysinfo` 多 `disk_reads`；`qemu-check.sh` 提早加了 `-m`。
  - **驗收結果（PR #92）**：上面每一項都有測試（`user/mmap.c`）。kernel 跑它時每讀一個磁區就讓別人先跑，沒拿好的鎖、先算好再睡的地方都會走到。替身工具鏈：MMAP.ELF 34 個磁區，跑起來讀 9 個；SHELL.ELF 29 個讀 20 個；HELLO.ELF 3 個讀 2 個。HEAP.ELF、FORK.ELF、PIPE.ELF 沒有改。實驗：`read` 整段拿著 `fat_lock` → `mutex: PANIC: locked twice by the same task`，不用等到 mmap 的測試，開檔案的第一個測試就停；共用的頁等碰到才配 → 父行程讀到 0；`pipe_write` 先看環再碰使用者的頁 → 兩個人寫的混在一起。**自審抓到的**（修掉並補了測試）：執行中的程式檔可以被改寫；承諾沒有算 page table；磁碟滿了的判斷要在放掉鎖之前；結束了、還沒被 `wait` 的行程佔住檔案；一次 pipe 讀寫被切在頁的邊界。payload 100832 bytes（替身），上限 131072。

- [x] **PR #36 — swap：頁框不夠時搬到硬碟**　`L`
  - **三大觀念**：①不在記憶體裡的 PTE，P = 0 時其他 31 個位元 CPU 都不看，正好拿來記「在硬碟的第幾格」　②挑誰出去：CPU 每次用到一頁會把 PTE 的 A 位元設成 1，時鐘演算法繞著走，A 是 1 的清掉給第二次機會，是 0 的搬走　③有的頁不用寫出去：沒改過的 text 直接丟掉，要用再從檔案讀
  - **設計**：
    - 硬碟上多一塊 swap 區（大小寫在 `layout.h`），放在檔案系統與最後那個測試磁區之間，`disk-check.py` 看的是最後一個磁區，不用改；`SCRATCH_LBA` 會移動。以頁為單位，用一張 bitmap 記哪一格有人用。寫 swap 不用 flush：重開機之後裡面的東西本來就沒有意義。
    - `pmm_alloc_user_frame` 拿不到時搬走一頁再試。沿著每個行程的使用者區 page table 走，不用另外記「這個頁框是誰的」；和別人共用的（COW、共用映射）、page table、kernel 自己的頁都不搬。
    - #34 的「不多答應」改成：答應的總數不能超過空頁框加上空的 swap 格。
    - **`user_range_ok` 的陷阱**：它先檢查整段、再由呼叫者複製。替第二頁騰位子時，可能把剛檢查過的第一頁搬走。改成一頁一頁做：這一頁弄進來、抄完，再看下一頁。原本「有一頁不合法就一個 byte 都不碰」的保證，用先查一遍 VMA 來保住。
    - 測試用小記憶體開機（QEMU 的 `-m`，`qemu-check.sh` 要能指定），程式要的比空頁框多。確切的大小實作時量。
  - **常見錯誤**：搬走之後沒清 TLB（還在用舊的翻譯寫已經給別人的頁框）；先改 PTE、還沒寫完硬碟就把頁框給別人；`fork` 抄到 P = 0 的 PTE 時當成沒有這一頁；行程結束沒還 swap 的格子；把正在載入、或正在被 kernel 複製的頁搬走；搬出去本身又需要配頁框。
  - **驗收**：小記憶體的機器上，一個程式寫滿比空頁框還多的記憶體、再從頭讀一遍，每一頁都對，印出搬出與搬進幾次；兩個這樣的程式輪流跑也對；text 頁被丟掉之後照樣跑得下去；`fork` 之後兩邊的內容都對；swap 也滿了就回 -12，不會停機；結束後 swap 的格子全部空出來；128 MB 的正常開機一次都不搬。
  - **決策（PR #94）**：swap 區固定 2 MB（512 格，LBA 513 起），PTE 用 bit 11 當記號。每一格不是一個 bit，是一個計數：`fork` 之後兩邊指著同一格。硬碟是輪詢的，所以從挑到還頁框全程關中斷，不用「正在搬」這種中間狀態；代價是搬一頁的時候整台都在等。指針沿著全部 `struct vm` 的 VMA 走，不沿著 page table。唯讀的 text 丟掉之後回到「答應了、還沒配」，和 #34 的帳接得起來。騰位子放在給使用者頁框的地方（`pmm_take_user_frame`），搬到空的比 32 個多為止；kernel 自己要頁框時不搬，只留下最後 8 個給要回來的頁輪流用。`MAP_SHARED` 的頁不搬，所以只給真的空著的頁框。`user_range_ok` 變成只問 VMA，不弄頁進來；`pipe` 要連著的一段，弄完再檢查一遍。`swap_init` 排在 VM.ELF 前面，之前的測試都是在沒有 swap 的機器上量的。`mem` 多一行。
  - **驗收結果（PR #94）**：上面每一項都有測試（`user/swap.c`，8 MB 的機器：空頁框 1760 個、swap 512 格）。寫比空頁框多 300 頁再讀回來，0 頁錯；兩個行程加起來比頁框多，都對；沒有 swap 的同一台機器第一個 `mmap` 就 -12。實驗：不清 TLB → 程式讀到別人的頁，被結束；`fork` 跳過 P = 0 → 子行程看到 0；不看 A 位元 → 一直在用的 60 頁，繞五圈讀回來 300 次，看 A 是 60 次。**自審抓到的**（修掉並補了測試）：`fork` 放不下一張 page table、而那 4 MB 剛好全在硬碟上時，會少抄一段卻說成功；承諾都兌現之後，kernel 可以把最後的頁框拿光，硬碟上的頁就回不來；給不起的 `MAP_SHARED` 會先把大家的頁搬走才說不行；`wait`、`pipe`、`ps` 抄給使用者失敗時照樣說成功。payload 105408 bytes（替身），上限 131072。
  - **範圍外、之後再說**：128 KB 的檔案系統快滿了（真的工具鏈做出來的程式比替身大，249 個 cluster 剩 24 個），階段十要先調大 `FS_SECTORS`。`fat_open` 找一個檔案要讀 30 個左右的磁區（每一項都從根目錄的頭走起），#38 改目錄時一起處理。


## 階段十（選修：檔案系統進階）

> 2026-12-30 排定，同一天做完。目標：接得下去（#37）、分得了類（#38）、斷了電也不會壞（#39）。份量由小到大。
> 現在 `>` 只能整個重寫，所有檔案擠在根目錄的 64 格裡，寫到一半斷電會留下壞掉的東西。第三點做影片時實測過（`step_videos/step23/exp/`，讓 kernel 停在一半、再從主機讀映像檔）：
> 空檔案第一次寫，斷在 FAT 之後，漏掉 1 個 cluster；蓋掉原有的內容，斷在一半，檔案變成新舊混在一起。
>
> **不靠階段八、九**：想先做也可以。若階段九已經做完，有兩處要多看：檔案映射也握著開檔物件，#38 改檔案的識別方法時要一起改；swap 不經過 #39 的日誌。
> #39 一定要最後：它要包住前面每一種寫法，先做的話，每加一種寫法都要回頭改。仍然是 FAT12，主機上的工具照樣讀得懂。

- [x] **PR #37 — 接在檔尾寫：lseek 與 `>>`**　`M`
  - **三大觀念**：①位移屬於開檔物件，不屬於檔案：`lseek` 只改這個數字，不碰硬碟　②「接在檔尾」不能拆成先移到檔尾、再寫：兩個行程會移到同一個地方，後寫的蓋掉先寫的；要在拿著鎖的時候才看檔案多長　③開檔的旗標：建立、清空、接在後面是三件事
  - **設計**：
    - `open` 加 `O_APPEND`：沒有就建，有就保留。現在的 `O_CREATE` 是「建立加清空」，而且別人開著就回 `-EBUSY`；接在檔尾不清空，所以別人開著也可以。每次 `write` 在 `fat_lock` 裡先用 `fat_refresh` 拿到最新的大小，再從那裡寫。
    - `lseek(fd, off, whence)`：從頭、從目前、從檔尾算。超過檔尾回 -22（`fat_write` 不准在檔尾之後留洞）；主控台、pipe 與 socket 回 `-ESPIPE` 29。
    - shell 的 `split` 現在看到第二個 `>` 就說語法錯誤，改成認得連在一起的 `>>`。
  - **常見錯誤**：在 `open` 時就把位移設成檔尾（之後別人又寫了，就蓋掉人家的）；檔案剛好是 512 的倍數時，沒接上新的 cluster；`>>` 只在前後有空白時認得；`fork` 出來的兩個行程共用位移，忘了這件事就以為是壞掉。
  - **驗收**：`echo a >> log.txt` 三次之後 `wc` 是 3 行；兩個行程各接 100 行，一行都不少、沒有一行被切開；`lseek` 到中間再讀，和從頭讀到那裡的一樣；大小剛好 512 bytes 的檔案接得下去；對 pipe 用 `lseek` 回 -29。順便補上做影片時建議的一項：兩個檔案輪流變長，兩個都要完整（FAT12 的項目擠在一起，寫一個時蓋掉隔壁，現在的測試抓不到）。
  - **決策（PR #96）**：先把檔案系統從 128 KB 調到 256 KB（`FS_SECTORS` 512、FAT 兩個磁區、503 個 cluster），後面的 swap 區與測試磁區跟著往後移；日誌要的保留磁區留給 #39 自己加。旗標拆成三個：`O_CREATE`（沒有就建）、`O_TRUNC`（有就清空）、`O_APPEND`，`creat` 是前兩個一起，不認得的旗標回 -22。位移在 `do_write` 每一段拿著 `fat_lock` 時才移到檔尾；另外一把 `append_lock` 讓超過 512 bytes 的一次 `write` 不會被切開（全部的檔案共用一把）。FAT 不只一個磁區之後，只寫改過的。主機上的 `fsck.py` 提早在這一步做（`test_fsck.py` 把映像改壞，看它抓不抓得到），#38 再教它走子目錄。`cat` 只讀到開始時的檔尾，不然 `cat a >> a` 會寫到硬碟滿。
  - **驗收結果（PR #96）**：上面每一項都有測試（`user/append.c`、`tests/files.expect`，QEMU 關掉之後再用 `fsck.py` 檢查）。實驗：開檔時就把位移設成檔尾 → 兩個行程各接 100 行只剩 100 行；沒有 `append_lock` → 一筆 1000 bytes 的被切成兩半；寫 FAT 時不留住隔壁的 4 個 bit → 別的檔案的鏈接錯，開機測試照過、`fsck.py` 抓到。**自審抓到的**（修掉並補了測試）：讀不出目錄被當成「沒有這個檔」，`>>` 會把原本的檔案清空（實測真的會）；清空檔案時讀不出目錄會多建一個同名的；目錄項寫失敗時 `write` 照樣說成功。payload 106884 bytes（替身），上限 131072。
  - **留給後面**：FAT 的兩個磁區不能一起寫，斷在中間時鏈的尾巴可能接到一個「沒人用」的 cluster（#39）；`fat_open` 每一項都從根目錄的頭走起，打開後面的檔案要讀幾十次（#38 改走訪目錄時一起修）。

- [x] **PR #38 — 子目錄與路徑**　`L`
  - **三大觀念**：①目錄也是檔案，內容是一格一格的目錄項；根目錄是特例，大小固定、不在資料區　②路徑是一段一段走出來的，`.` 和 `..` 是硬碟上真的存在的兩個目錄項　③目前的目錄屬於行程：`fork` 會繼承，所以 `cd` 一定要是 shell 的內建指令
  - **設計**：
    - `fat.c` 處處假設「第幾項」是指根目錄的第幾項（`struct fat_file` 的 `entry`、`fat_dir`、`find_raw`、`update_entry`）。改成「哪一個目錄的第幾項」，走訪目錄寫成一個函式，根目錄與子目錄共用。`file.c` 的 `open_count[entry]` 也是用根目錄的編號當索引，要跟著改，不然兩個目錄裡的第 3 項會被當成同一個檔案。
    - `mkdir`、`rmdir`、`chdir`、`getcwd` 四個 system call；`readdir` 多一個路徑參數，`struct dirent` 多一個「是不是目錄」。這兩個改的是 ABI，shell 與開機測試的 `abi` 要一起改。路徑最長 64 個字，每一段仍然是 8.3。PCB 記目前的目錄。
    - 新的目錄：先配一個 cluster 清成 0、寫好 `.` 與 `..`，才在上一層加目錄項；裝滿了就再接一個 cluster。`rmdir` 只准刪空的，有行程的目前目錄在裡面就回 `-EBUSY`。
    - shell 加 `cd`、`pwd`、`mkdir`、`rmdir`，`ls` 收路徑。`cd` 之後還要找得到 `cat`：指令名字裡沒有 `/` 就一律到根目錄找，這就是最簡單的 PATH。
    - `mkfat.py` 現在跳過子目錄，改成會做；`fs/` 原有的檔案照舊先配 cluster，NOTES.TXT 的鏈（2 9 16 23）才不會變。
  - **常見錯誤**：新目錄的 cluster 沒清 0，舊檔案的內容被當成目錄項；`..` 指到根目錄時沒寫 0（FAT 的規定），主機的工具會說壞掉；`/` 的 `..` 沒有特別處理；把目錄當檔案寫；`rmdir` 沒跳過 `.` 與 `..`，永遠說不是空的；目錄項的大小欄位，目錄規定是 0，照大小讀就什麼都讀不到。
  - **驗收**：建三層目錄、在最裡面寫檔、`cd` 進去、用 `../..` 走回來；兩個目錄裡同名的檔案各是各的，一個開著時刪得掉另一個；一個目錄放超過 16 個檔案（要第二個 cluster）；刪不空的目錄回 `-ENOTEMPTY`；重開機之後都還在；主機上的檢查腳本（見 #39）走得完整棵樹；`cd` 之後 `cat`、`wc` 照跑；空的 cluster 回到原本的數字。
  - **決策（PR #98）**：收路徑的函式多一個「從哪個目錄走起」；目錄用第一個 cluster 代表，根目錄是 0（和硬碟上 `..` 寫的一樣）。走訪目錄只剩一個 `next_entry`，`fat_open` 每個目錄只看一遍（以前每一項都從頭找）。`fat.c` 與 `process.c` 的錯誤碼一律改成負的 errno，不再各自編號。`open_count[]`、`run_count[]` 兩個陣列拿掉，開著的檔案串成一串，用「哪個目錄的第幾項」比。目錄不能 `open`（-EISDIR），要用 `readdir`；`.` 與 `..` 會列出來，由 shell 的 `ls` 藏起來。`rmdir` 的最後一段是 `.` 或 `..` 回 -EINVAL。`cd` 不給參數回根目錄。提示字元沒有改。
  - **驗收結果（PR #98）**：上面每一項都有測試（`user/dirs.c`、`tests/dirs.expect`，中間重開機一次，關機之後 `fsck.py` 走完整棵樹）。實驗：目錄的 cluster 不清 → 剛建好的目錄有 625 項；只比第幾項 → 沒人開著的檔案刪不掉；不看有沒有人在裡面 → 漏掉的 cluster。故意弄壞 38 個地方，都有測試變紅。**自審抓到的**（修掉並補了測試）：`mkdir` 寫目錄項失敗時把 cluster 還回去，可是目錄項已經在硬碟上，下一個檔案會蓋掉它；`host` 換了目錄就默默不看 DNS.TXT；和卷標同名的檔案打不開。payload 111980 bytes（替身），上限 131072。
  - **留給後面**：`mkdir` 要寫 4 個磁區，斷在中間會漏掉一個 cluster（#39）；`append_lock` 還是全部的檔案共用一把；沒有 `rename`。

- [x] **PR #39 — 寫到一半斷電也不壞：日誌**　`L`
  - **三大觀念**：①一個動作要改好幾個磁區，硬碟一次只保證一個：斷在中間就是半套　②write-ahead log：先把要改的磁區完整寫進日誌、再寫一個「這一批有效」的標記，最後才改真正的位置；開機時有標記就重做一遍，沒有就當作沒發生過　③重做兩次和一次的結果一樣，所以重做到一半又斷電也沒關係
  - **設計**：
    - **先做會紅的測試**：主機的 `scripts/fsck.py` 檢查映像檔（兩份 FAT 一樣、每條鏈走得完、沒有兩個檔案共用 cluster、沒有漏掉的 cluster、大小和鏈對得上）。kernel 讀一個由主機寫好的數字 N，第 N 次寫硬碟之後就停機；`scripts/crash-test.sh` 讓 N 從 1 跑到這個動作寫完為止，每次都重開機再檢查。先證明現在會紅。
    - **日誌放哪裡**：FAT 開頭的保留區（BPB 裡本來就有「保留幾個磁區」的欄位，現在是 1）。主機的工具照規格會跳過它。`FS_SECTORS` 加上同樣多，249 個 cluster 不變。
    - **一批多大**：`fat_write` 一次最多 512 bytes，改到的磁區是資料、兩份 FAT、目錄項，再加上目錄變長時的幾個，八個以內。每個 FAT 的寫入動作（建檔、寫、刪、`mkdir`、`rmdir`）包成一批，`disk_write` 改成先記著，最後一起寫。
    - **順序**：日誌的內容 → flush → 標記（帶檢查和）→ flush → 真正的位置 → flush → 清掉標記。`ata_write` 現在每次都 flush，順序本來就有保證；可以改成只在這幾個地方做。
    - **保證到哪裡**：每一段 512 bytes 不是全有就是全無，檔案系統一定完整。一次 `write` 很多段時，斷電後可能只有前面幾段。這和一般檔案系統一樣，文件要寫清楚。
  - **常見錯誤**：標記和內容之間沒有 flush，硬碟先寫了標記；重做之後忘了清標記，下次開機把舊的內容又蓋回去；一批裡同一個磁區改了兩次，讀到的卻是硬碟上舊的；失敗的一批沒有把記憶體裡的 `fat_buf` 還原；測試直接殺掉 QEMU 就當成斷電（主機的快取還在，測不出漏掉的 flush，這一點要老實寫）；慢硬碟的 CI 測試沒有多給時間，寫的次數變成兩倍多。
  - **驗收**：建檔、第一次寫、接在檔尾、蓋掉中間、刪檔、`mkdir`、`rmdir`，每一種在每一個寫入點都停過一次，重開機後 `fsck.py` 全部通過，內容不是舊的就是新的；在重做的途中再停一次也一樣；把標記前的步驟拿掉一個，測試會紅；正常開機不重做任何東西；`tests/slow-disk.expect` 照過。
  - **決策（PR #100）**：日誌 16 個磁區（標記 1、內容最多 15），`FS_SECTORS` 512 → 528，cluster 仍是 503 個。標記與內容用一個命令一起寫，檢查和連內容一起算，所以中間不用多一次 flush；一批只有兩次 flush（日誌之後、真正的位置之後），清標記不用。**斷電測試沒有照原本的設計**（kernel 讀一個 N、第 N 次寫入之後停機）：改成用 QEMU 的 `blklogwrites` 錄下每一次寫入與 flush，在主機上做出停在每一步的硬碟，再用真的 kernel 開機重做（`scripts/crash-test.py`）。這樣連「flush 之前的寫入哪幾個落地不一定」也測得到，漏掉 flush 會紅，kernel 裡也不用放測試用的停機程式。失敗的一批連記憶體裡的 FAT 一起還原，#38 的「失敗時還 cluster」跟著拿掉。日誌寫失敗又清不掉標記就不准再寫。
  - **驗收結果（PR #100）**：沒有日誌時 65 個斷電的地方有 23 個問題（`main` 那一版是 66 個有 31 個）；有日誌時 28 批、186 次寫入，367 種斷電後的硬碟全部通過，內容不是舊的就是新的，重做到一半又斷電的 42 種也是。拿掉任何一個 flush、檢查和、清標記都會紅；故意弄壞 23 個地方都有測試變紅。正常開機印 `journal: nothing to redo`。**自審抓到的**（修掉並補了測試）：寫一段資料時後半段的磁區讀不出來，檔案多一個 cluster、大小卻沒跟上（以前就有）。payload 116652 bytes（替身），上限 131072。
  - **留給後面**：每個動作自己一批，不合併，所以慢；沒有在真的硬碟上拔過電源；`mount` 會擋下「一批放不下日誌」的檔案系統，這一條沒有自動測試（我們只有一種映像）。


## 階段十一（選修：多核心）

> 2026-12-30 排定，2026-12-31 開工，同一天全部完成。目標是 QEMU 用 `-smp 2` 開機時，兩個行程真的同時在跑。
> **一定要排在最後**：這個 kernel 幾乎每一處共用的資料都靠「只有一顆 CPU，關中斷就沒有人插得進來」（`irq_save` 有三十幾處，system call 裡更是整段都靠它）。多一顆 CPU，這句話就不成立，每一處都要重看。
> 先做的話，之後每加一個功能都要多想一層；最後做，只要看一次。代價是前面的階段做得越多，這裡要看的就越多。
> （2027-01-01 又排了階段十二到十五，都在它之後：那些階段每加一份共用的資料，就要當場決定歸哪一把鎖。）
>
> 做法是先求對、再求快：叫醒第二顆（#40），用一把大鎖把整個 kernel 包起來，讓「關中斷就安全」暫時又成立（#41），兩顆一起跑使用者程式（#42），最後才把大鎖拆細（#43）。做到 #42 就已經達成目標，#43 可以只做一部分。
> 只開一顆 CPU 時，所有原本的測試都要照過；多核心的測試另外開一份 `tests/smp.*`。QEMU 的 TCG 在一般的 x86 主機上預設每顆 CPU 用一條執行緒，兩顆真的同時跑，競爭會真的發生；正因為這樣，一次綠不代表沒有競爭，CI 要重複跑。
> **會跟著前面變的地方**：網卡的環與 netd（#30、#31）、VMA 與 swap（#34、#36）、日誌（#39）都是新的共用資料。它們現在還不存在，要怎麼上鎖開工時再定；下面只寫看得到的。

- [x] **PR #40 — 叫醒第二顆 CPU**　`L`
  - **三大觀念**：①開機時只有一顆 CPU 在跑（BSP），其他的（AP）睡著，要由 BSP 用中斷叫起來　②每顆 CPU 有自己的 local APIC，暫存器都在實體位址 0xFEE00000，同一個位址、各看到各的　③AP 醒來時在 real mode，Step 1 到 Step 10 走過的路，它要自己再走一遍
  - **設計**：
    - **有幾顆**：從 ACPI 的表找（RSDP → RSDT → MADT，裡面列出每顆的 APIC ID）。不用比較簡單的 MP table：讀 SeaBIOS 的原始碼，它每個實體封裝只列第一顆，而 QEMU 6.2 起 `-smp 2` 是一個封裝裡的兩個核心，所以推論只會看到一顆（還沒實跑）。ACPI 的表在記憶體的高處，不在一對一映射的 4 MB 裡，要先映射才能讀。
    - **叫醒**：BSP 送 INIT，等 10 ms，再送 STARTUP，帶一個 1 MB 以下、對齊 4 KB 的頁號（例如 0x1000：E820 的地圖在 0x500，kernel 從 0x7E00 起，中間空著）。先把一小段組語複製到那裡：real mode → GDT → protected mode → 載入 kernel 的 CR3、開分頁與 CR0.WP → 換上自己的堆疊 → 跳進 C。
    - 每顆 CPU 要自己的一份：GDT 裡的 TSS（載入 TSS 會把它標成使用中，不能共用）、kernel 堆疊、目前的 task。IDT 可以共用同一份，但每顆都要自己 `lidt`。
    - 這一步 AP 只報到、把自己的號碼寫進一格，然後關著中斷 `hlt`。鍵盤、計時器、網卡的中斷照舊經過 8259 只進 BSP。
  - **常見錯誤**：AP 的程式碼用了連結時的位址（它被複製到別的地方了）；兩顆 AP 用同一個堆疊；沒開 CR0.WP，AP 上的 copy-on-write 就失效；映射 APIC 的頁沒關快取；打開 BSP 的 local APIC 時動到 LINT0，8259 的中斷從此進不來；AP 直接呼叫 `vga_write`，和 BSP 的字混在一起。
  - **驗收**：`-smp 2` 印出兩顆 CPU 與各自的 APIC ID、第二顆報到；`-smp 4` 四顆都到；不加 `-smp` 時只有一顆，原本的測試全過；monitor 的 `info cpus` 看得到第二顆；AP 讀回自己的 CR0、CR3、TR，和 BSP 該一樣的一樣、該不同的不同。
  - **決策（PR #102）**：關於 QEMU 的推論**實跑確認是對的**：`-smp 2` 的 MP table 只列 1 顆，`-smp 2,sockets=2` 才列 2 顆；ACPI 的 MADT 兩種都對。GDT 仍是一份，裡面多留 8 格 TSS（`MAX_CPUS` 8），第 n 顆用 `0x28 + 8n`。AP 的 CR0 整個照抄 BSP 的，不是只設 PG 與 WP：剛醒來時 CD、NW 是 1，快取關著。AP 的堆疊從 heap 拿。沒有打開 BSP 的 local APIC（送 IPI 用不到），LINT0 完全沒碰；計時器與收 IPI 到 #42 才需要。ACPI 的表用一個 4 頁的窗口（`0xFEF00000`）映射來讀，讀完就拿掉。
  - **驗收結果（PR #102）**：`-smp 1、2、4` 都對；另外測了 10 顆（只用前 8 顆）、有空插槽（`-smp 1,maxcpus=4`，沒插的不叫）、沒有 ACPI（`-M pc,acpi=off`，只用一顆）、叫一顆不存在的（放棄，堆疊有還）。`scripts/smp-check.py` 拿 QEMU 的 `info registers -a` 和 kernel 印的比 CR0、CR3、TR。故意弄壞 16 個地方，14 個有測試變紅；另外兩個（放棄之前不送 INIT、讀完表不拿掉窗口）測不到。**自審抓到的**（修掉）：BSP 不在表的前 8 顆時會多叫一顆、寫到陣列外面；放棄之後太早還堆疊；送不出去的 IPI 會關著中斷等到永遠。payload 120336 bytes（替身），上限 131072。
  - **留給後面**：AP 只報到、睡著；沒有在真的機器上試過；`tss_set_kernel_stack` 只改第 0 顆的（#42 才有別顆換 task）。

- [x] **PR #41 — spinlock 與一把大鎖**　`M–L`
  - **三大觀念**：①關中斷只管得到自己這一顆，擋不住另一顆　②原子指令：`xchg` 讀與寫之間沒有人插得進來，spinlock 就是一直試到換到為止；拿著的時候要關中斷，不然自己的 handler 會等自己　③大鎖（big kernel lock）：同一時間只有一顆在 kernel 裡，原本「關中斷就安全」的程式碼全部暫時又對了
  - **設計**：
    - **先看到壞掉**：兩顆各把一個變數加一百萬次，只用 `irq_save` 保護，結果會少；換成 spinlock 才對。
    - **大鎖的規則**：在 ring 0 就拿著它。從 ring 3 進 kernel（system call、中斷、例外）時拿，回 ring 3 之前放；`hlt` 之前放、醒來再拿。原本就在 ring 0 被中斷打斷的，不用再拿一次。鎖跟著 CPU 走、不跟著 task 走，所以 `schedule` 換 task 時不用動它。
    - `task.c` 的 `current`、時間片、「需要重排」都改成每顆 CPU 一份；目前是哪一顆，由 local APIC 的 ID 查。
    - AP 這時可以進 kernel 了，跑一個自己的 idle。mutex 與 wait queue 都不用改，它們在大鎖裡面。
  - **常見錯誤**：拿著 spinlock 時中斷開著；同一顆 CPU 拿兩次（要認得、印出來停機，和 mutex 一樣）；`hlt` 時沒放，另一顆永遠進不來；某一條回 ring 3 的路忘了放（`fork` 的子行程、第一次進 ring 3、signal 的處理函式各走各的路）；等鎖的迴圈沒加 `pause`；用一般的變數當鎖，編譯器把它搬走。
  - **驗收**：加總的測試先紅後綠；兩顆同時一直呼叫 `getpid`、`write`、`sbrk`，結果都對；開機測試在 `-smp 1` 與 `-smp 2` 都全過，`-smp 2` 重複跑 20 次；故意拿掉大鎖，測試會紅。
  - **決策（PR #104）**：「我是第幾顆」讀 TR，不讀 local APIC 的 ID：每顆的 TR 本來就不同（#40），一條指令，沒有 ACPI 的機器也能用。大鎖放在 `isr_stubs.S` 的共同入口與出口，用「被打斷的地方在不在 ring 0」判斷要不要拿；`hlt` 著的那一種用回去的位址認（`cpu_idle_wake`）。拿與放都檢查 IF 與拿著的人，用錯了印出來停機，一顆 CPU 就看得到。AP 這一步沒有時鐘、也沒有 IPI，所以它的 idle 只能空轉看有沒有 task，開機測試完就讓它 `hlt`（`smp_park`）；task 固定在建立時指定的那一顆（`task_spawn_on`）。兩顆同時呼叫的是 `getpid`、`sbrk`、`mmap`、`munmap`、`write` 與 #PF（`user/calls.c`；`sbrk` 不能縮小，還記憶體用 `munmap`）。
  - **驗收結果（PR #104）**：兩顆各加一百萬次，只關中斷會少（少多少每次不同，偶爾一個都不少），用 spinlock 每次都對。拿掉大鎖，`CALLS.ELF` 每次都錯。`-smp 2` 重複開機 20 次都過（CI 每次 10 次，`scripts/repeat.sh`）；`-smp 4`、8 顆也過；`-smp 1` 原本的測試全過。故意弄壞 16 個地方，都有測試變紅（3 個是補了測試或檢查才抓到）。payload 124400 bytes（替身），上限 131072。
  - **自審抓到、排到 #42 的**：`pd_set` 只清自己這一顆的 TLB。swap 搬走一個行程的頁時，它可能正在別顆 CPU 上跑，會繼續用已經還掉的頁框。這一步還不會發生（swap 打開之前 AP 就睡了）。

- [x] **PR #42 — 兩顆一起跑行程**　`L`（階段十一的目標 🎯）
  - **三大觀念**：①排程從「換誰上來」變成「每顆各挑一個」：同一個 task 不能被兩顆同時挑走　②每顆 CPU 要自己的時鐘：PIT 的 IRQ0 只進 BSP，AP 用自己的 local APIC timer　③CPU 之間靠中斷（IPI）互相通知：有事做了，把睡著的那一顆叫起來
  - **設計**：
    - 仍然只有一個 task 的環，大鎖保護它；`schedule` 只挑 READY 的，正在另一顆上跑的是 RUNNING，自然會跳過。`ps` 多一欄 CPU。
    - **每顆一個 idle**：現在「pid 0 永遠可以跑」保證排程一定找得到人，但一個 pid 0 不能同時在兩顆上。AP 各有一個自己的 idle task，不進環、不能被 `kill`。pid 0 繼續當 init，只在 BSP。
    - local APIC timer 用 PIT 量一次速度，設成同樣的 100 Hz；AP 的 tick 只扣自己的時間片，開機以來的 tick 仍由 BSP 一個人加。
    - `task_ready` 之後，如果有別顆閒著，送一個 IPI。signal 與 Ctrl+C 不用改：目標在另一顆上跑時，下一個 tick 進 kernel 就會看到，最多晚 10 ms。
    - **要重看的地方**：`reap` 只避開「目前的 task」，現在要避開每一顆目前的；`task_exit` 之後到換走之前，還站在自己的堆疊上。每顆各自 `paging_switch`。swap 不能搬正在別顆上跑的行程的頁（那一顆的 TLB 還記得；#41 自審）。
  - **常見錯誤**：兩顆的 tick 都去加 `pit_ticks`，時間快一倍；IPI 的 EOI 送給了 8259，不是 local APIC；task 還沒完全換走就標成 READY，被另一顆挑去，兩顆用同一個堆疊；AP 沒更新自己的 TSS esp0；閒著的 CPU 一直搶大鎖，忙的那顆反而變慢。
  - **驗收**：兩份純計算的程式同時跑，總時間明顯比一份接一份短（門檻實作時量，CI 的機器忙閒不定，要留餘地）；`ps` 看得到兩個 running 在不同的 CPU；管線、`fork`、signal、sleep、檔案與網路原本的測試在 `-smp 2` 都過，重複跑 20 次；Ctrl+C 停得掉在另一顆上跑的 `loop`；全部閒著時兩顆都在 `hlt`；結束後頁框與 heap 不變。
  - **決策（PR #106）**：
    - `pick` 只多一個條件：pid 0 只在第 0 顆上跑。`reap` 不用改：大鎖讓「結束」到「換走」之間別顆進不來。
    - 每顆 AP 自己量自己的計時器（用 PIT），量好才算報到完成。BSP 的 local APIC 只在 BIOS 已經打開時才用，不自己去開：打開它而 LINT0 還遮著，8259 的中斷就進不來了；沒開的話，只是收不到 IPI，下一個 tick 也會看到。
    - **和上面的設計不同：swap 可以搬正在別顆上跑的行程的頁。** 只跳過它們的話，小程式要記憶體、而佔滿記憶體的那一個一直在別顆上跑時，會一頁都搬不到，答應過的頁就給不出來。做法是 `klock_stop`：拿著大鎖送一個 IPI，等那一顆停在大鎖外面（它不在 ring 3，碰不到使用者的頁），才看 PTE、才搬；它進來時先清 TLB。這也是只有大鎖時的 TLB shootdown。
    - `task_ready` 有人閒著才送 IPI，沒有就照舊讓自己重排。測試數的是收到幾次 IPI，不量時間（主機忙的時候什麼都慢）。
    - `sysinfo` 多了 `cpus`、`psent` 多了 `cpu`（沒在跑是 −1）。
  - **驗收結果（PR #106）**：兩份計算 54 個 tick 變 27 個（一顆 CPU 時兩種做法一樣）；門檻是快四分之一，最多試 5 次。比 CPU 多一個的死迴圈會輪流。`ps` 看得到 LOOP 與 SHELL 都是 running、在不同的 CPU。閒著時問 QEMU 10 次，每顆至少 7 次在 `hlt`。`scripts/smp-suite.sh 2` 把 signal（Ctrl+C、kill）、files、dirs、ping、dns、swap 用兩顆再跑一次，重複 20 輪都過；`tests/smp.expect` 也重複 20 次都過；`-smp 1` 原本的測試全過。故意弄壞 20 個地方，都有測試變紅。payload 127664 bytes（替身），上限 131072：下一步要加大。
  - **自審抓到的**（修掉）：等大鎖時頁被別顆搬走，#PF 的錯誤碼就過時了，沒有錯的程式會被殺掉（重現過一次，另外寫了每次都抓得到的測試）；AP 量計時器時被主機打斷會除以 0 或量錯；開機測試裡 pid 0 可能被別人擠掉、永遠等不到；IPI 沒有設 bit 14。
  - **留給後面**：pid 0 等的事情由別顆做完時，最多晚 10 ms 才發現（它不睡在 wait queue 上，沒有人會去叫）。沒有在真的機器上試過。

- [x] **PR #43 — 拆開大鎖**　`L`（可以再切成幾個 PR，一把鎖一個）
  - **三大觀念**：①先量再拆：大鎖只在很多行程同時進 kernel 時才擋路　②鎖的順序：兩把鎖以不同的順序拿，總有一天會互等　③TLB shootdown：每顆 CPU 的 TLB 是自己的，這顆改了頁表，要用 IPI 叫別顆也清掉
  - **設計**：
    - 先記下每顆在大鎖前等了多久、是誰拿著。拆的順序照數字決定；預計是 PMM、kernel heap、排程的環，再來是 pipe 與每個 wait queue。`fat_lock` 已經是一把獨立的 mutex，它底下的硬碟驅動一次本來就只能做一件事。
    - 不在大鎖裡之後，`sleep_on` 要「放掉保護條件的那把鎖」與「睡下去」一次做完，不然又回到 Step 25 的 lost wakeup。介面會多一個參數，所有呼叫的地方都要改。
    - 每把鎖寫明保護什麼、可以在拿著誰的時候拿它；拿錯順序時印出來停機。
    - **哪裡需要 shootdown**：行程只有一條執行緒，自己的頁表只有自己在用，所以多半不用；要的是大家共用的 kernel 區解除映射，以及 #36 的 swap 搬走別的行程的頁。後者最簡單的做法是不搬正在別顆上跑的行程。到時候照 swap 實際的樣子決定。
  - **常見錯誤**：拿著 spinlock 睡著；等別顆回覆 IPI 的時候關著中斷，而對方也在等我；拆了鎖但漏掉一條路（通常是結束行程或錯誤處理的那一條）；只拆不量，變快了多少說不出來；相信「跑了一次沒壞」。
  - **驗收**：兩顆同時大量 `sbrk`、`fork`、讀寫 pipe，結果都對，比只有大鎖時快（印出前後的數字）；故意用相反的順序拿鎖，檢查會抓到；kernel 區解除映射之後，另一顆再碰它會 #PF，不會讀到舊的；`-smp 2` 與 `-smp 4` 的全部測試重複跑 20 次；`-smp 1` 沒有變慢。
  - **決策（PR #107，一個 PR 做完）**：
    - **照數字拆**。兩份一樣的工作一起跑，記下誰拿著大鎖讓別人等最久：要記憶體的三種工作（`mmap`、`sbrk`、`fork`）第一名都是 #PF；pipe 是讀和寫各一半。所以拆的是 #PF（PMM 一把、共用的頁框 16 把）、pipe（每條一把）、排程的環與 wait queue（一把）。
    - **和上面的預計不同：kernel heap 沒有拆。** 它在每一種工作裡都不是擋路的人，呼叫它的人多半也本來就拿著大鎖。沒拆的還有檔案系統、swap、網路、`fork`、`exit`、`mmap`、`munmap`；拆完 #PF 之後，後四個變成第二名，但是它們同時動到行程表、heap、開檔物件，要先把那些都拆了才輪得到。`kmalloc`、`kfree`、`mutex_lock`、`swap_make_room`、`task_exit` 開頭都查「有沒有拿著大鎖」，漏掉的路第一次走到就停機。
    - 順序：大鎖 → 共用的頁框 → pipe → 排程 → PMM。每次拿都查手上有沒有同一級或更後面的，不用真的撞上就抓得到。
    - 不拿大鎖就開始的只有 #PF、`getpid`、`sbrk`、對 pipe 的 `read` / `write`；走到一半要用硬碟、檔案、swap 或程式錯了，才用 `klock_need` 去拿，拿到之後從頭再看。
    - 介面多一個 `sleep_on_lock(q, l)`，原本的 `sleep_on` 沒有改：還是大鎖保護的條件照舊用它。
    - 排程的鎖由換走的 task 拿、換進來的 task 放。`task_stop` 多記一個「正在搬誰的頁」：換 task 不用大鎖之後，看的時候沒在跑，不代表等一下也沒有。
    - shootdown：`unmap_page` 用 #42 的 `klock_stop` 叫每一顆都到大鎖門口，進來時清 TLB。等的時候手上不能有小鎖，會查。
    - `KERNEL_SECTORS` 256 → 320（160 KB），檔案系統與 swap 區往後移 64 個磁區。
  - **驗收結果（PR #107）**：`-smp 2`，兩份一起做，只有大鎖 → 拆開（tick）：記憶體 41 → 24、heap 30 → 20、`fork` 26 → 20、pipe 21 → 13（門檻是快八分之一，最多試 5 次）。順序反了、漏通知別顆清 TLB 都抓得到。故意弄壞 24 個地方，都有測試變紅。`-smp 2` 與 `-smp 4` 各重複 20 次的結果寫在 PR 的說明裡。payload 139900 bytes（替身），上限 163840。
  - **`-smp 1`**：記憶體、heap、pipe、`getpid` 和 #42 一樣快（差 1–3 個 tick），`fork` 49 → 26（COW 改成一次複製 4 bytes）。**有一種變慢，和驗收寫的不同**：兩個行程用 pipe 一人一句、每一句都換人，69 → 80 個 tick，慢約 16%。每次換人都多拿、多放一把鎖，沒有辦法省。
  - **自審抓到的**（修掉，各有每次都抓得到的測試）：一頁兩個人用、只多答應了一個頁框，兩顆同時寫時都去拿，沒做錯事的程式會被殺掉（300 次裡 299 次），答應的數目也會短暫變成負的；swap 讀回一頁的中途總數少一，不拿大鎖的 `sbrk` 會要不到記憶體；kernel 寫一頁 COW 時，騰位子搬走的剛好是它，會停機。
  - **過程中抓到的**：叫醒不存在的 CPU 時，先替它登記了複製頁用的緩衝區，之後那塊記憶體還掉了，第 7 顆就把使用者的頁抄到 heap 上（只有 8 顆 CPU 時會壞）；改成由那顆自己登記。
  - **留給後面**：沒有在真的多核心機器上試過；`unmap_page` 每次都停住全部的 CPU，現在只有測試會用到。


## 階段十二（選修：TCP，用你的瀏覽器打開 myVibeOS 的網頁）

> 2027-01-01 排定，同一天開工，2027-01-02 全部完成；階段十二到十五是同一天排的。網路在階段八停在 UDP：一次 `write` 就是一個封包，掉了就算了。這個階段做 TCP，目標是在主機的瀏覽器打開 myVibeOS 自己送出來的網頁。
> 順序：先學會打招呼與說再見（#44），再讓資料源源不絕地流（#45），線路不好時也不壞（#46），然後抓別人的網頁（#47），最後讓別人來抓我們的（#48）。DHCP、IPv6、TLS 都不做，所以 `https://` 的網站抓不到。
>
> **階段十二到十五共同的前提**（2027-01-01 在 main 7729e8e 用替身工具鏈量的）：
> - kernel 139900 / 163840 bytes，剩約 23 KB。階段八的五步長了約 21 KB，所以這個階段可能剛好放得下；超過時照 Step 43 的做法再加 64 個磁區（32 KB），`FS_LBA`、`SWAP_LBA`、`SCRATCH_LBA` 與測試裡的數字跟著移。載入的結尾現在是 0x2FE00，加上 .bss（約 47 KB）離 0x80000 還很遠。
> - 檔案系統 503 個 cluster 空 221 個（約 110 KB），根目錄 64 項用了 35 項。真的工具鏈做出來的程式比替身大，所以實際更少。每個階段都要放新程式，快滿時先調大 `FS_SECTORS`（Step 37 做過一次）。
> - **多核心已經在了**：階段十一寫過「排最後，只要看一次」。之後每加一份共用的資料，都要當場決定歸哪一把鎖；沒有特別理由就留在大鎖裡，新的測試在 `-smp 2` 也要過（加進 `scripts/smp-suite.sh`）。
> - system call 的號碼從 34 接著編。號碼、大小與印出來的字開工時再定；下面寫死的是現在的程式碼或規格就看得到的限制。標「推論」的是讀原始碼或規格得到的，沒有實跑過。
>
> **對面是誰**：還是 QEMU 的 user 網路。以下讀自 QEMU 8.2.2 與 libslirp 4.7.0 的原始碼（推論）：
> - 連到 10.0.2.2 的某個 TCP port，會變成主機上連到 127.0.0.1 同一個 port 的連線；主機上沒有人在聽，就回我們一個 RST。libslirp 不是轉送封包，它自己就是一份完整的 TCP（BSD 那一份），所以對面會重送、也會等。
> - 反過來要用 `hostfwd`：主機的瀏覽器連 127.0.0.1:8080，libslirp 先**接起來**，再從 10.0.2.2 送一個 SYN 給 10.0.2.15 的 port 80。所以我們沒有人在聽的時候，瀏覽器看到的是「連上了，馬上被關掉」，不是「連不上」。
> - 這條線從不掉封包、也不亂序。#46 要自己做一條壞的。

- [x] **PR #44 — 建立與結束連線：三次握手、正常關閉**　`L`
  - **三大觀念**：①連線是兩邊各記一份狀態，線上什麼都沒有：SYN、SYN＋ACK、ACK 三個封包，讓兩邊都知道對方的起始序號，而且知道對方也知道　②兩個方向分開關：FIN 的意思是「我說完了」，不是「我不聽了」，所以關一條連線通常要四個封包　③TIME_WAIT：先關的那一邊要再等一陣子，因為最後一個 ACK 可能掉了，而且舊的封包可能還在路上
  - **設計**：
    - `socket` 多一種 `SOCK_TCP`。`connect` 對 ping、UDP 只是記住對方；對 TCP 要送 SYN、睡到連上或失敗為止：成功 0、被拒絕 `-ECONNREFUSED` 111、沒有人理 `-ETIMEDOUT`。`close` 送 FIN。這一步只開關，收送資料是下一步。
    - **連線要比 fd 活得久**：`sock_close` 現在當場把 socket 還掉，而且註解寫明它不會睡（`reap` 也會呼叫它）。TCP 關掉 fd 之後還有 FIN 要等、TIME_WAIT 要過，所以連線是另一個物件（新檔 `kernel/tcp.c`），socket 只是指著它；`close` 只把它標成「程式不要了」，剩下的由 netd 做完。
    - **時間到要做的事由 netd 做**：它現在睡在接收佇列上直到有封包，改成 `sleep_on_until`，期限是所有連線裡最早的那一個。之後的重送也用同一套。期限常常是 system call 新設的（`connect`、`write`、`close`），那時 netd 已經睡了：只要新的期限比較早，就要叫醒它。它的條件也從「網卡有封包」變成「網卡有封包、有到期的、或下面那條佇列有東西」。
    - netd 送封包一律走 `ip_reply`（不睡）。閘道的 MAC 60 秒過期，那一刻要送的封包會被丟掉，同時問一次 ARP；#46 有了重送，就會自己好。
    - **連到自己**：`emit` 遇到自己的位址會直接呼叫接收的那一段。UDP 與 ping 沒事，TCP 收一個就要回一個，會一層套一層，套在 4 KB 的 kernel 堆疊上。改成放進一條佇列、叫醒 netd，由它拿。
    - 收到不屬於任何連線的 TCP 封包，回 RST（收到的本身就是 RST 就不回）。起始序號跟著時鐘走，再加上每次連線都不同的一段，不從 0 開始。TIME_WAIT 照規格是兩倍的封包最長壽命，規格取 2 分鐘；我們取 30 秒、等 60 秒。連線表有固定格數，滿了先丟最老的 TIME_WAIT。
  - **常見錯誤**：SYN 與 FIN 各佔一個序號，忘了加 1，之後每個 ACK 都差一；序號直接用 `<` 比（32 位元會繞回來，要相減再看正負）；檢查和漏了假的標頭；收到 RST 又回 RST，兩邊互丟不停；先送出 SYN 才把連線放進表裡，回覆比登記還早到（Step 31 同一個坑）；只照四個號碼裡的 port 找連線，連到不同機器的兩條混在一起；標頭長度欄位沒檢查，讀到封包外面。
  - **驗收**：主機上一支小程式（`scripts/tcp-stub.py`，和 `dns-stub.py` 同一個想法）聽幾個 port：接了等我們關、接了馬上關、接了丟 RST。三種都走到該走的狀態；沒有人聽的 port 回 -111；10.0.2.99 回 -113；主機從 `hostfwd` 連進來而沒有人在聽，pcap 裡看得到我們回的 RST；`pcap-check.py` 照序號走完每一條連線；自己連自己不會把堆疊用光；開關 100 次之後，連線表、heap 與頁框都回到原本。
  - **決策（PR #111）**：
    - 連線表 16 格，靜態的。`held`（還有 fd 指著它）與狀態分開記，兩個都沒有才是空的。滿了丟最早到期的 TIME_WAIT，都在用就回 `-ENOBUFS`。
    - 這一步 `read` 只等「結束」（FIN 回 0、RST 回 -104），`write` 回 `-ENOSYS`，視窗說 0。
    - 多一個 system call `netstat`（34）與 shell 的 `netstat` 指令：驗收要看得到連線表，TIME_WAIT 也要看得到。
    - 送給自己的只有 TCP 進佇列，ping 與 UDP 照舊當場處理（開機測試靠它算得準）。沒有網卡也啟動 netd，所以沒有網卡也能自己連自己。
    - 自己連自己的 port 就是「兩邊的 SYN 交錯」，還沒有 `listen` 也測得到 SYN_RCVD 與 CLOSING。
    - `tcp.c` 也在主機上編譯（`make tcp-test`，`tests/net/`）：對手與時鐘都是假的，QEMU 演不出來的都在這裡。
  - **和上面的預計不同**：
    - 自己連自己、當場處理，這一步先壞的是狀態（停在 LAST_ACK），還沒有深到用光堆疊。
    - 閘道的 MAC 過了 60 秒還是會拿來用，同時去問新的（Step 32 就是這樣寫的）；會被丟掉的只有「有別的程式正在重新問」的那一小段時間。
    - 對方接了馬上丟 RST，QEMU 還沒跟我們說連上就知道斷了，我們看到的是 -111。所以測試的對手等 0.3 秒才丟。
    - QEMU 的網路收到 RST 也會回 RST，所以「不能用 RST 回 RST」是真的會碰到的，不是理論。
  - **驗收結果（PR #111）**：208 條連線照序號走完；三種對手、-111、-113、從 `hostfwd` 連進來的都對；線斷了 10 秒後回 -110；60 秒後表是空的，記憶體和開始時一樣。`-smp 2` 重複 9 次、`-smp 4` 重複 4 次都過。故意弄壞 36 個地方，33 個有測試變紅；另外三個：兩個在現在的程式裡沒有差別（佇列裡同時最多一個封包、送出去之後到睡著之間不會有人插進來），一個要配完一萬多個 port 才碰得到。payload 145852 bytes（替身），上限 163840。

- [x] **PR #45 — 收送資料：一條不分段的 byte 流**　`L`
  - **三大觀念**：①TCP 給程式的是一串 byte，不是一個一個封包：寫三次、對方可能一次讀完　②序號數的是 byte：ACK 的意思是「這個號碼之前的我都收到了」，一個 ACK 可以確認好幾個封包　③視窗：每個封包都告訴對方「我還放得下多少」，對方放不下時就停下來等，這叫流量控制
  - **設計**：
    - 每條連線一個傳送環、一個接收環，各 8 KB（從 heap 拿）。`write` 抄進傳送環就返回，滿了就睡；`read` 有多少拿多少，空的就睡，對方說完了（FIN）而且讀光了才回 0。和 pipe 的規則一樣，所以 `cat`、`wc` 這類程式直接能用。
    - 視窗就是接收環還空著多少。給網卡的接收環只有 31 格，8 KB 大約是 6 個滿的封包，一條連線塞不滿它；很多條一起來就可能，掉的靠 #46。
    - SYN 裡帶 MSS 1460，也看對方的；對方沒說就當 536（規格的預設值）。每收到一段就馬上回 ACK，不延遲、也不湊小封包（Nagle）：先求看得懂，之後要加再加。
    - 對方的視窗變成 0 就停，等它送新的視窗來。我們自己從 0 變大時，要主動講一聲；但是只空出一點點不講，不然對方會一直送很小的封包。
    - 對方丟了 RST、或已經沒有人要聽：`write` 回 `-EPIPE` 並送 SIGPIPE（和 pipe 一樣），`read` 回 `-ECONNRESET` 104。
  - **常見錯誤**：把一次 `read` 當成對方的一次 `write`，程式只在封包剛好對齊時正確；同一段資料的前半已經收過，整段又抄一次；FIN 比最後一段資料早到就先回 0（FIN 也有序號，要排在資料後面）；視窗算成「讀走了多少」而不是「還空多少」；先算好環裡有多少、再去碰使用者的頁：那一頁可能要從硬碟讀，睡著的時候環已經變了（Step 35 的 pipe 同一個坑）；送出去的資料馬上從傳送環拿掉，#46 就沒有東西可以重送。
  - **驗收**：送 100 KB 給主機、主機原樣送回來，一個 byte 都不差（比序號算得出來的內容，不只比長度）；主機故意很慢才讀，我們的 `write` 會睡、視窗到 0 再打開，pcap 裡看得到；反過來，我們睡著不讀時，主機送來的不超過我們說的視窗；每次只寫 1 byte、與一次寫 20000 bytes，對方收到的都一樣；主機先關，我們讀完剩下的才看到檔尾；兩條連線同時跑不會混在一起。
  - **決策（PR #113）**：
    - 環的位置就是「序號除以 8192 的餘數」，所以一條連線的資料只有六個序號，沒有另外的頭尾。兩個環一起從 heap 拿 16 KB，進 TIME_WAIT 就還掉。
    - 說出去的視窗記的是界線（`rcv_told`），只往右，空出一個滿的封包以上才移動；空出半個環就主動送一個 ACK。收資料的上限也是這條界線，不是真的空位。
    - 程式關掉的時候還有沒讀的資料，送 RST，不送 FIN（RFC 9293 3.10.4 與 2525 2.17）。#48 會用到。
    - 對方說的 MSS 小於 64 當成 64，大於 1460 當成 1460；選項長度亂寫就不再往下看。
    - 程式關掉之後，只要還收得到對方的東西，10 秒的期限就重新算：還有幾千個 byte 要送、對方讀得慢的時候，不能時間到就切掉。
    - 對方的視窗只聽「確認到最新那一號」的封包，沒有照規格另外記 `SND.WL1`、`SND.WL2`：同一個確認號、晚到而視窗不同的，會被誤信，下一個封包就改回來。
  - **和上面的預計不同**：
    - 視窗「到 0」只在對方那一邊看得到。我們這一邊停在 992：QEMU 的 TCP 也不填小的空位，所以它停下來的時候還剩不到一個封包。pcap-check 改成看「小到放不下一個封包，之後又打開」。
    - 忘了主動說視窗打開，不會永遠卡住：QEMU 那一邊大約 5 秒會自己送一段來問。所以那個測試是「變慢」，由主機上的測試抓。
    - 每讀一點就說一次，QEMU 送來的封包沒有變小（同一個原因），壞處是我們多送十倍的 ACK。
  - **驗收結果（PR #113）**：100 KB 來回、每次 1／1461／20000 bytes、對方 3 秒後才讀（6 MB）、我們晚讀、兩條同時、對方切斷，全部逐 byte 核對過；送出 6.3 MB、收 400 KB，沒有一個 byte 超過對方說的視窗。故意弄壞 38 個地方，37 個有測試變紅，另一個（FIN 到了而環還沒讀完就回檔尾，換一種寫法）和原本的意思一樣。payload 148220 bytes（替身），上限 163840。
    - 跳號、又不佔序號的封包（單純的 ACK）不回。規格說要回，可是自己連自己掉了一段的時候，兩邊的 ACK 都是跳號的，會永遠回下去，netd 就不做別的事了。
  - **留給 #46**：
    - 自己連自己、每次只寫 1 byte，netd 來不及拿的時候佇列（32 個）會滿，多的就丟掉；現在那條連線會停住。
    - 自己送不出去的（MAC 正在問、網卡的格子滿了）也算送過了，要靠重送補。
    - 程式關掉時對方的視窗是 0、10 秒內又沒打開，剩下的資料會不見；有了視窗探測就會一直問。

- [x] **PR #46 — 掉封包也不壞：重送與重排**　`L`
  - **三大觀念**：①沒有人會告訴你封包掉了，只能等太久沒有回音就當它掉了：等多久要用量的，而且要隨著線路變　②後面的先到：不是壞掉，先收著，等前面的補上才一起交出去　③壅塞控制：掉封包多半是路上塞車，所以掉了不只要重送，還要送慢一點；視窗是怕對方塞，這個是怕路塞
  - **設計**：
    - **逾時**照 RFC 6298：沒量過之前 1 秒，量到之後用平均加四倍的變動，下限 1 秒，每次逾時加倍。重送過的那一段不拿來量（分不出回音是回答第幾次的）。連續太多次就放棄，`read`、`write` 回 `-ETIMEDOUT`。SYN 與 FIN 也要重送。
    - **亂序**：每條連線最多留 4 段在後面的，前面的到了就接起來；留不下就丟，反正對方會再送。
    - **快速重送**：連著收到 3 個一樣的 ACK，就不等逾時，先補那一段。
    - **壅塞視窗**：做最小的一版（從小的開始、每收到一個 ACK 加一些，逾時就砍回去）。RFC 9293 規定一定要有；我們的視窗只有 8 KB，看得到效果的機會不多，這一點要在章裡老實寫。
    - **視窗探測**：對方說 0 之後，那個「打開了」的封包也可能掉，兩邊就永遠互等。隔一陣子送 1 個 byte 去問。
    - **一條壞的線**：主機上一支小程式 `scripts/bad-wire.py`，照固定的亂數種子丟掉、重複、對調、延遲封包。接法（推論，還沒試過）：網卡接 `-netdev socket,udp=…`，每個 Ethernet 封包是一個 UDP 封包，小程式收下、加工、交給第二個 `socket`；它再用 QEMU 的 `hubport` 接到原本的 user 網路。對面仍然是 libslirp 那份完整的 TCP。種子固定，壞的樣子大致重現得出來；時間仍然會飄，所以每個種子要重複跑。
  - **常見錯誤**：拿重送過的封包量時間，量到的越來越離譜；計時器只在送的時候設，ACK 來了沒有重設，好好的連線突然重送；逾時就把整個視窗重送一遍，越塞越多；亂序的那幾段重疊時抄錯位置；`close` 之後就不再重送，最後一段資料掉了對方永遠等；在 IRQ0 裡直接送封包；只測「掉資料」，沒測「掉 ACK」「掉 SYN」「掉 FIN」。
  - **驗收**：掉一成、重複、對調的線路上，來回 100 KB 還是一個 byte 都不差；分別只丟第一個 SYN、SYN＋ACK、最後一個 ACK、FIN，都接得起來、關得掉；整條線斷掉，`write` 在期限內回 -110，不會卡住；沒掉封包的線路上一次都不重送；pcap-check 數得出重送幾次、間隔有沒有加倍；拿掉重排、快速重送、視窗探測其中一個，都有測試變紅或明顯變慢。
  - **決策（PR #114）**：
    - 重送不另外記「送過哪些段」：逾時就把 `snd_nxt` 退回 `snd_una`，照平常的路再送；`snd_max` 記著送到過哪裡。對方的確認一跳過去，`snd_nxt` 跟著跳。
    - 先到的資料直接放進接收環裡它該在的位置，另外只記 4 段「從哪裡到哪裡」，不用另外的緩衝區。FIN 的號碼也先記著。
    - 放棄：資料重送 5 次（63 秒），SYN 送 4 次（15 秒）。規格建議 100 秒以上與 3 分鐘，我們取短的。
    - 每條連線還是只有一個期限：重送、視窗探測、FIN_WAIT_2、TIME_WAIT 不會同時需要。Step 44 的「10 秒沒有消息就放棄」拿掉了。
    - 視窗是 0、而程式已經關掉的連線，探測也只到放棄的次數為止，不然對方可以讓它永遠佔著一格。
    - 不帶資料的封包用 `snd_max` 當序號，不是 `snd_nxt`；視窗是 0 的時候用 `snd_una`。用 `snd_nxt` 的話，重送到一半時對方會把我們的 ACK 當成舊的，不看裡面的確認，兩邊都停住。這是主機上亂丟封包的測試抓到的。
    - 測試的主力在主機上：自己連自己，中間的線用亂數丟、重複、晚送，400 輪不到兩秒（`make tcp-test`）；另外跑過一次 2000 輪。
  - **和上面的預計不同**：
    - 接線的辦法和推論的一樣，`-netdev socket,udp=` 加 `hubport` 就行，QEMU 8.2.2 試過。它自己在量大的時候也會掉幾個封包。
    - SYN+ACK 掉了，QEMU 那一邊要等 6 秒才自己再送，不理我們重送的 SYN。
    - 亂來的那條線量到的：兩個方向各丟一成，來回 100 KB 要 10 到 20 秒，大多花在等逾時（一次最少一秒，而且一趟只補一個洞）。
  - **驗收結果（PR #114）**：每一種封包各丟一次都接得起來、關得掉；第三段掉了不用等一秒就補上；視窗打開的那一句掉了，問得到；線斷了之後隔 1、2、4、8、16 秒重送，63 秒回 -110；沒有掉封包的線上一次都沒有重送。故意弄壞 50 個地方，都有測試變紅。`-smp 2` 也過。payload 150460 bytes（替身），上限 163840。

- [x] **PR #47 — 當客戶端：在 shell 抓一個網頁**　`M`
  - **三大觀念**：①HTTP 就是約好格式的文字：一行要求、幾行標頭、一個空行，再來是內容　②邊界要自己找：TCP 不分段，標頭到哪裡為止、內容多長，都要從 byte 流裡讀出來　③名字、位址、port、路徑：一個網址裡每一段交給不同的一層
  - **設計**：
    - 只有 ring 3 的新程式 **GET.ELF**，kernel 多半不用改：`get http://10.0.2.2:8000/notes.txt`，內容寫到標準輸出、狀態與錯誤寫到 fd 2，所以 `get … > page.htm` 與 `get … | wc` 直接能用。名字用 #33 的 `dns.c` 查。
    - 用 HTTP/1.0：對方送完就關，內容到檔尾為止；有 `Content-Length` 就拿來核對，少了要說。不做 chunked、轉址（印出要去哪裡就好）與 https（說明白，不要讓人以為壞了）。
    - shell 一行最多 64 個字，長網址打不下；要不要放寬開工時看。
  - **常見錯誤**：以為標頭一次 `read` 就讀得完（空行可能剛好切在兩次中間，`\r\n\r\n` 要跨過緩衝區找）；換行只送 `\n`；少了 `Host`，很多網站回 400；對方中途斷線，把抓到一半的當成完整的；把標頭也寫進檔案；沒有名字時忘了給 port 80。
  - **驗收**：主機跑 Python 內建的 `http.server`，抓回來的檔案和原檔一樣（大小剛好是 MSS 倍數的、0 bytes 的、100 KB 的各一個；大的只算檢查和，不存硬碟）；404 印得出來、結束碼不是 0；標頭一次只送 1 byte 也讀得對；內容比 `Content-Length` 少會說；抓到一半按 Ctrl+C 停得掉、連線會關。手動：有網路的機器上 `get http://example.com/`。
  - **決策（PR #115）**：
    - kernel 沒有改。一次只交出一個 byte 的 `next` 是唯一呼叫 `read` 的地方，上面的人不知道 byte 是哪一次來的，所以標頭怎麼切都一樣；內容還是一整塊一整塊寫出去。
    - 有 `Content-Length` 就讀到那裡為止，不等對方關。
    - 狀態不是 2 開頭的：說明那一頁不寫到標準輸出，不然 `get … > page.htm` 會存到一份「找不到」。
    - `Transfer-Encoding` 一律說不會。HTTP/1.0 的要求照規矩不會收到它，當作沒看到的話，每一段的長度會混進內容。
    - 對方寫的字要印到畫面上，只留看得見的，不然它可以移動游標。
    - 送要求的時候忽略 SIGPIPE，送完就改回來：一連上就被切斷的話，要說得出來；寫到標準輸出的那一種照舊，跟著停。
    - 讀不懂內容（兩個不一樣的長度、分段送）要等看完狀態才算錯：轉址與 404 的內容本來就不讀。
    - 標頭最多讀 32 KB，不然對方可以一直送、永遠沒有空行。
    - shell 一行 64 個字沒有放寬。
  - **和上面的預計不同**：測試多了一個故意出怪招的網站（8001）：一次一個 byte、少送、送到一半切斷、搬走、只說一半、不是 HTTP。100 KB 的那一個硬碟放不下，只用 `wc` 對大小、行數與字數，沒有比每一個 byte（#45 的來回 100 KB 比過）。
  - **沒有試過**：`get http://example.com/`，這台機器上不了那個網站。
  - **驗收結果（PR #115）**：三個檔案抓下來和原檔一樣，硬碟由 fsck 核對過；404、301、少送、切斷、查不到名字、沒有人聽，都說得出來，結束碼是 1；`/stall` 按 Ctrl+C 停得掉，連線進 TIME_WAIT。故意弄壞 31 個地方，都有測試變紅。`-smp 2` 也過。payload 和 Step 46 一樣。

- [x] **PR #48 — 當伺服器：讓瀏覽器打開 myVibeOS 的網頁**　`L`（階段十二的目標 🎯）
  - **三大觀念**：①聽的 socket 和講話的 socket 是兩種：`listen` 的那一個永遠不傳資料，每來一個客人，`accept` 給一個新的 fd　②還沒 `accept` 就已經連上了：握手由 kernel 做完、排在佇列裡等程式來領　③一個伺服器同時服務很多人：一個客人一個行程，是最老也最好懂的辦法
  - **設計**：
    - 三個 system call：`bind(fd, port)`、`listen(fd, 幾個)`、`accept(fd)`。握手做到一半的與等人領的都算進佇列，滿了就不理新的 SYN，對方會再送。`accept` 給的 socket 沿用原本的讀取期限。
    - **HTTPD.ELF**：`accept` → `fork` → 子行程讀要求、送檔案、關掉。只給 `/WWW` 底下的檔案，`/` 是 `INDEX.HTM`；檔名是 8.3。再加一頁當場算出來的（開了多久、剩多少記憶體、`ps`），證明這個網頁真的是這台機器送的。
    - **子行程誰來收**：`wait` 只能指名等一個，伺服器不能停下來等。用 Unix 的老辦法，不用改 kernel：`fork` 兩次，中間那個馬上結束，孫子變成孤兒，由 pid 0 收。行程表只有 8 格，所以最多同時服務約 5 個客人，滿了就先不 `accept`，讓客人在佇列裡等。
    - **瀏覽器會先多開幾條連線、什麼都不說**：Chromium 的文件寫明它會預先建立連線。一次只服務一個人的伺服器會卡在一條不說話的連線上，所以一定要能同時服務，而且讀要求要有期限。
    - **主機這一邊**：`make run-web` 加上 `hostfwd=tcp:127.0.0.1:8080-:80`，在主機的瀏覽器開 `http://127.0.0.1:8080/`。不加進平常的 `make run`：主機的 8080 有人在用的話，QEMU 會直接開不了機。只綁 127.0.0.1，區域網路上的別人連不進來。
  - **常見錯誤**：`fork` 之後父行程忘了關客人的 fd，瀏覽器一直轉圈等不到結束；還沒把要求讀完就回答、關掉，送出去的是 RST，瀏覽器把整頁丟掉；回 RST 給佇列滿了的 SYN，瀏覽器馬上放棄（不理它才會再試）；伺服器先關，TIME_WAIT 都堆在我們這邊，把連線表佔滿；重開 HTTPD 時 port 還有 TIME_WAIT 就不給 `bind`；網址裡的 `..` 走出 `/WWW`；寫到一半客人走了，SIGPIPE 把伺服器也結束掉。
  - **驗收**：CI 用主機的 `curl` 抓每一個檔案，和 `fs/` 裡的一樣；6 個同時抓都對；先開 3 條不說話的連線，第 4 條照樣拿得到網頁；`GET /../NOTES.TXT`、太長的要求、亂七八糟的要求都不會讓伺服器結束；連續 200 次之後連線表、行程表、heap 與頁框都回到原本；在壞的線路（#46）上也抓得完整；`-smp 2` 一樣。手動：在主機的瀏覽器打開首頁與那一頁當場算的，重新整理數字會變。
  - **決策（PR #116）**：
    - 在聽的 port 另外一張小表（4 格），不是連線。還沒有人領的連線用一個指標指著它，那就是佇列；最多 8 條，握手做到一半的也算。
    - 佇列滿了、表滿了、記憶體不夠，都當作沒收到 SYN。還沒有人領就被切斷的，當作沒來過；好好說完再關的，照樣給 `accept`。
    - 對方用同一個 port 又來、序號在後面的話，TIME_WAIT 讓位，新的起始序號排在上一條後面。
    - `bind` 只看別的 socket 有沒有選這個 port，不看連線。選過 port 的 socket 不能再 `connect`。
    - `write` 也照 socket 的期限：多久沒有進展，不是總共多久。沒有它的話，只要檔案、不收的客人可以永遠佔著一個行程。
    - HTTPD 讀要求有兩個期限：5 秒沒有動靜，總共 10 秒。要求最多 2 KB。送的時候 30 秒沒有進展才放棄：本來也是 5 秒，會掉封包的線上，同一段掉三次就被誤殺了（1＋2＋4 秒）。
    - 路徑先把 `%xx` 變回來再檢查，只收看得見的字，每一段不能用「.」開頭。錯誤頁裡不放對方寫的字。
  - **和上面的預計不同**：
    - 滿了的時候還是會先 `accept`、`fork` 失敗再等，不是先不 `accept`：沒有辦法事先知道行程表有沒有空位。新來的一樣在佇列裡等。
    - 測試抓到一個 #46 留下的：收過的封包整個丟掉，連上面的新確認也沒看。兩邊幾乎同時關的時候，我們的 FIN 要白白等一秒再送一次。現在確認照看。自審又找到一個 #46 留下的：我們關了之後，對方把視窗關了又開，FIN_WAIT_2 的 60 秒就不算了，一直不關的客人可以把表佔滿。
    - 現在看那一頁的時候，行程表裡常常有一個 zombie：fork 兩次的中間那個，剛結束、還沒有人收。
  - **會掉封包的線上**：SYN 掉過、要求又掉了的客人，對方（libslirp）要等 6 秒才再送，HTTPD 只等 5 秒，會先關掉。測試照瀏覽器的辦法，什麼都沒收到就再連一次。
  - **留給以後**：沒有 SYN cookie，擋不住惡意灌 SYN 的人。伺服器被 Ctrl+C 的時候，正在服務的客人也一起斷。
  - **沒有試過**：真的瀏覽器。這台機器沒有，只用 `curl` 與自己寫的客人試。
  - **驗收結果（PR #116）**：主機的 `curl` 抓每一個檔案都和 `fs/WWW` 一樣；6 個一起抓都對；3 條不說話的連線之後，第 4 條 3 秒內拿得到；18 種走出去的路徑都是 404；太長、亂寫、說到一半、一次擠一個字、看到一半就走，伺服器都還在；關掉馬上再開，連續 200 次之後連線、行程、heap 與頁框都回到原本。會掉封包的線上（兩個方向各丟一成）也一個 byte 都不差。`-smp 2` 都過。故意弄壞 52 個地方，都有測試變紅。payload 152892 bytes（替身），上限 163840。


## 階段十三（選修：執行緒）

> 2027-01-01 排定，2027-01-02 開工，同一天做完。現在兩顆 CPU 可以同時跑兩個**行程**，記憶體各自一份，要合作得靠 pipe 或 `mmap` 的共用頁。這個階段讓**同一個程式**有兩條以上的執行緒，用兩顆 CPU 一起算同一份資料。
>
> **新程式碼不多，要重看的很多**：階段九到十一有好幾處寫著「行程只有一條執行緒，自己的東西只有自己在用」。Step 43 就是靠這句話，讓 #PF 與 `sbrk` 不拿大鎖。這句話從 #50 起不成立，所以先分清楚什麼屬於行程、什麼屬於執行緒（#49，還不准同時跑），再讓它們真的同時跑（#50），最後給程式好用的鎖（#51）。這和階段十一「先求對、再求快」是同一招。
>
> **不靠階段十二**，想先做也可以。如果階段十二已經做完，`tcp.c` 的 socket 也要照 #49 的規則：有人睡在上面時，別的執行緒把它關掉。

- [x] **PR #49 — 一個行程，兩條執行緒**　`L`
  - **三大觀念**：①行程是「擁有東西的人」，執行緒是「在跑的人」：位址空間、fd、目前目錄屬於行程，暫存器與兩個堆疊屬於執行緒　②共用不用另外做：兩條執行緒的 CR3 一樣，同一個指標指到同一個 byte　③結束有兩種：這一條做完了，或整個行程不做了
  - **設計**：
    - `struct task` 現在兩種身分混在一起。拆出 `struct process`：`vm`、`files`、`cwd`、`pgid`、signal 的處理函式、結束碼、有幾條執行緒；`struct task` 留下堆疊、狀態、睡在哪裡、signal 的遮罩。process.c 那張 `procs[]` 表本來就是行程的雛形，從它長出來。**先只搬家、行為不變**，原本的測試一行都不改就要過，再加新功能；份量太大的話可以自己成一個 PR。
    - `thread_create(fn, arg, 堆疊頂)`、`thread_exit(值)`、`thread_join(編號, &值)`。使用者的堆疊由 `user/thread.c` 用 `mmap` 要，kernel 只配它自己的那 4 KB。`mmap` 的格子現在只有 8 個，兩段之間也不留空隙：要加格子，而且每段之間空一頁，堆疊用超過才會 #PF，不是寫進別人的堆疊。
    - `getpid` 是行程的號碼，執行緒另有自己的。`exit` 結束整個行程，`main` 返回也是；一條執行緒 #PF，整個行程都結束。`wait` 要等到最後一條走了才算。signal 送給行程，由其中一條去處理。`fork` 只複製呼叫的那一條。`exec` 先讓其他的都結束。
    - **這一步先不准同時跑**：`pick` 多一個條件，同一個行程已經有一條在別顆上跑，就跳過它的其他條。位址空間的競爭因此先不會發生，留給下一步。
    - 但是**睡著的時候會換人**，所以有三處現在就要修：一條睡在 `read` 裡，另一條把那個 fd 關掉，`sock_close` 的註解說「沒有 fd 指著它，就不可能有人睡在上面」，這就不對了，system call 從頭到尾要自己拿著一份參考；兩條先後碰到同一頁還沒讀進來的 text，第二條等到 `load_lock` 之後要再看一次 PTE，不然那一頁會配兩次；一條在 `vm_fault` 裡等硬碟，另一條把那一段 `munmap` 掉，它手上指著的那一格 VMA 已經清掉、檔案也放開了（這時 PTE 是空的，只看 PTE 看不出來），所以等之前要自己拿一份檔案的參考，醒來要重新找 VMA。
  - **常見錯誤**：把區域變數的位址交給新執行緒，自己先返回了；`thread_create` 在迴圈裡都傳同一個 `&i`；執行緒的函式直接 `ret`，堆疊上沒有返回位址（要先放好 `thread_exit`）；結束的執行緒把自己正站著的堆疊 `munmap` 掉；行程結束時還有人睡在 pipe 上，位址空間先拆了；`ps`、`kill`、Ctrl+C 只認得第一條。
  - **驗收**：兩條執行緒寫同一個陣列，彼此看得到；全域變數是同一個、區域變數各一份；`join` 拿得到值；一條睡在 `read` 時另一條照樣跑；關掉別人正在讀的 pipe 與 socket，不會碰到已經還掉的記憶體；Ctrl+C 一次全停；一條寫壞指標，`wait` 拿到 -1；開關 200 條之後頁框、heap、承諾的頁數都回到原本；原本所有的測試沒有改。
  - **決策（PR #118）**：
    - 先搬家自成一個 commit，原本的測試一行都沒改就過了（只有 kernel heap 用掉幾頁那個數字，因為多了一種結構）；第二個 commit 才加功能。
    - system call 38 到 41：`thread_create`、`thread_exit`、`thread_join`、`gettid`。第一條的號碼就是行程的號碼。一個行程最多 16 條，含結束了還沒有人 `join` 的；太多了回 `-EAGAIN`。
    - kernel 的 task（netd 等）也各有一個 `struct process`，沒有位址空間而已，不用到處問「有沒有」。
    - `exit`、出錯、signal、`exec` 趕別條走，用的是同一個記號：記下來、叫醒睡著的，讓它們走到回 ring 3 的門口自己結束。最後一條收拾。
    - signal 有人醒著就等他走到門口，都睡著才叫醒一條，所以一個 signal 只處理一次。醒著的那一條如果正要結束，由它在走之前叫別條。
    - 開檔物件的人數改用 `lock` 加減：不拿大鎖的 pipe 讀寫也要加減它。
    - 執行緒的資料（`struct thread`）放在它自己那段堆疊的最上面，`user/thread.c` 一張表都沒有，兩條同時開新的也不會搶。
  - **和上面的預計不同**：
    - 找到的不只那三處。`open`、`accept` 先找好空的 fd 再睡，兩條會拿到同一個，改成做好了才找（`pipe` 中間不會睡，不用改）；`wait` 睡醒之後手上的那一格可能已經被別條收走，要重新找。
    - 原本的測試有改幾個數字：多了一個程式，所以 shell 的 pid、檔案個數不一樣；`mmap` 的格子從 8 個變 24 個，「還能再放幾段」跟著變。行為的那些一行都沒改。
  - **測不出來的**：拿掉「等硬碟時自己拿一份檔案的參考」，測試不會紅：檔案物件還掉了，那塊記憶體的內容剛好還在。兩條同時 `exit`，結束碼用先說的那一個，這一步同時只跑一條，遇不到。
  - **留給下一步**：一條在空轉、另一條剛醒的時候，最多要等 50 ms 才換得到它：叫醒的人去叫閒著的那一顆，可是那一顆這一步不准跑它。#50 拿掉那個條件就沒有了。
  - **留給以後**：關掉 fd 不會叫醒正睡在上面的人；`accept` 沒有期限，那樣要等到行程結束。`malloc` 還沒有鎖（#51）。
  - **驗收結果（PR #118）**：上面每一項都有一行在 `THREADS.ELF`，`-smp 1`、`2`、`4` 都過。開關 200 條之後頁框、承諾與 heap 一頁都不差。故意弄壞 27 個地方，23 個有測試變紅；其他 4 個，3 個是上面那兩種，1 個是 `exit` 時多叫醒幾個人，本來就沒有壞處。單一執行緒的行程沒有變慢：`busy` 在兩顆 CPU 上 54 → 27 個 tick，page fault、`sbrk`、`fork`、pipe、`getpid` 和 Step 43 差不到 1 個 tick。payload 156 KB（替身），上限 163840 bytes。

- [x] **PR #50 — 同一個行程在兩顆 CPU 上一起跑**　`L`（不可分割：拿掉「不准同時跑」的那一刻，下面每一項都要到位）
  - **三大觀念**：①「只有自己在用」是一個假設，不是事實：假設變了，靠它省掉的鎖都要還回來　②TLB shootdown：這一顆改了頁表，另一顆的 TLB 還記得舊的，而它們現在跑的是同一份位址空間　③新的一頁要先填好再放上去：一放上去，另一條執行緒馬上看得到
  - **設計**：以下是對照 main 7729e8e 找到的，開工時還要從頭再找一遍：
    - **VMA 表與 page table 要有鎖**。#PF 與 `sbrk` 現在不拿大鎖，兩條執行緒會同時改 `vm->area` 與同一個 PTE。每個位址空間一把 spinlock，順序排在大鎖之後、共用頁框的鎖之前。要讀硬碟、檔案、swap 的那幾種，照舊先拿大鎖，不能拿著這一把才發現要大鎖。
    - **`fill_page`** 先用可寫的權限映射、再填內容；關中斷擋得住自己這一顆，擋不住另一條執行緒讀到填到一半的頁。改成在一個每顆 CPU 自己的窗口裡填好，最後才寫 PTE。
    - **`cow_break`** 也是先換上新頁框再抄；而且它在拿到鎖之前就讀好了 PTE：兩條同時寫同一頁時，晚到的那一條會照舊的 PTE，把已經不是自己的頁框映射回來。拿到鎖之後要再看一次。
    - **要通知別顆的地方**：`munmap`（頁框還掉之後，別顆還寫得進去）、COW 換頁框、`fork` 把可寫改成唯讀、swap 搬走一頁。工具已經有了：`task_stop` 與 `klock_stop` 會讓正在跑這個位址空間的每一顆停在大鎖外面、進來時清 TLB。代價是要拿大鎖，所以只有一條執行緒的行程照舊走現在快的那條路。
    - **整個行程結束**：別條可能正在另一顆的 ring 3 裡跑。做法和 SIGKILL 一樣，先記下來、送 IPI，讓它們在回 ring 3 的門口自己走出去；最後一條走了才拆位址空間。
    - `pick` 的那個條件拿掉。
  - **常見錯誤**：只在自己這一顆 `invlpg`；先還頁框、再通知別顆；拿著小鎖去等別顆（它可能正在等這一把）；`user_range_ok` 檢查過了，真的抄的時候另一條已經 `munmap` 了（大鎖裡面的不會，pipe 那條不拿大鎖的路要看一遍）；用「跑了一次沒壞」當證據。
  - **驗收**：先紅：每一處都寫一個放大競爭的測試（在中間故意等一下），修好之前會壞；兩條執行緒同時第一次碰同一頁，只配一個頁框；一條一直寫、另一條 `fork`，子行程看到的不會變；一條一直讀、另一條 `munmap`，只會 #PF，不會讀到別人的資料；兩條一直 `mmap`、`munmap`、`sbrk`，帳最後是對的；在 `-smp 2` 與 `-smp 4` 各重複 20 次；只有一條執行緒時，`busy` 的數字和 Step 43 一樣；`ps` 看得到同一個行程的兩條在不同的 CPU 上跑。
  - **決策（PR #119）**：
    - 分成兩種。「多出來」的（補一頁、長 heap）拿 `vm->lock`，一把 spinlock，排在大鎖後面、COW 的鎖前面。「拿走或換掉」的（`munmap`、`fork`、COW 換頁框）拿大鎖，用 `task_stop` 讓別條停在門外，那時整個位址空間都是自己的。只有一條執行緒的行程不走第二種（`vm_busy`）。
    - 新的一頁在每顆 CPU 自己的窗口裡填好，拿鎖、再看一次，還是空的才放上去。窗口的虛擬位址和 swap 的放在一起（0xF4000000 起）。
    - 放大空隙用 `race_window()`：平常是 0，開機測試設成 3000 次空轉。不只一顆 CPU 的機器，開機時 `RACES.ELF` 跑兩次，一次放大、一次照平常。
    - `exit` 時送中斷叫別顆進 kernel，不等它的下一個 tick。
  - **和上面的預計不同**：
    - COW 沒有改用窗口。試過，`fork` 慢一成；換頁框的時候別條都停著，先換再抄沒有人看得到，不需要。
    - 不是記憶體的也有四處：查 fd 與多算一個人之間（加 `files_lock`）；進門時看是 pipe、拿到手卻不是（補拿大鎖）；`dup2` 先關再放，中間有一下是空的（改成一次換過去，這是測試抓到的）；兩條同時走到門口搶同一個 signal（拿到鎖之後再看一次）。
    - `user_pages_in` 最後要看的不只是「都在」，還有「都還可寫」：弄第二頁的時候等大鎖，別條可能剛好 `fork`，第一頁又變回唯讀。
  - **留給以後**：好幾條執行緒時，每一次 `munmap`、`fork`、換頁框都要拿大鎖、等別顆停。程式開頭的那個 4 MB 之外沒有 heap，所以補頁時 page table 一定已經有了；以後 heap 要更大的話，這裡也要想到兩條同時。硬碟只剩約 90 KB，階段十四要把檔案系統加大。
  - **驗收結果（PR #119）**：`RACES.ELF` 十一種搶法，每種幾十到幾百次，空隙放大與照平常的都過；`-smp 2`、`4`，記憶體 8 MB 與 128 MB；各重複 20 次。修好之前第一種就壞，連 shell 都開不起來。故意弄壞 19 個地方，14 個有測試變紅。其他 5 個：少送一個中斷、少清一個記號，只是慢一點；表寫到一半被別條看到、兩條同時改 signal 的記號，空隙只有幾個指令，撞不到；COW 少拿 `vm->lock`，還有大鎖或 COW 自己的鎖擋著。`ps` 看得到同一個行程的三條在三顆 CPU 上。單一執行緒沒有變慢：`busy` 五項和 Step 49 差不到 1 個 tick，page fault 還快了約一成（24 → 21）。payload 158 KB（替身）

- [x] **PR #51 — 好用的鎖，與真的快一倍的程式**　`M–L`（階段十三的目標 🎯）
  - **三大觀念**：①沒有人搶的時候，鎖不該進 kernel：一條原子指令就拿到了　②futex：只有搶不到才進 kernel 睡，而且 kernel 要在睡下去之前再看一次那個值，不然又是 lost wakeup　③條件變數：等的是「一件事」，不是「一把鎖」，所以放鎖和睡著要一次做完
  - **設計**：
    - 兩個 system call：`futex_wait(位址, 看到的值)`，值還一樣才睡；`futex_wake(位址, 幾個)`。kernel 用「哪個位址空間＋哪個位址」認人，照位址分成幾條 wait queue；同一條上可能有等別的位址的人，所以要在 PCB 記下位址，叫的時候挑對的。碰那個值之前，先把那一頁弄進來，再拿鎖（和 `pipe_read` 同一個順序）。
    - `user/thread.c`：mutex、條件變數、semaphore，都建在上面那兩個上。沒有人搶時一次 system call 都沒有。
    - `user/malloc.c` 加鎖：不加的話，兩條執行緒同時 `malloc` 會拿到同一塊。
    - **PRIMES.ELF**：數 N 以內的質數，1 條與 2 條各做一次，印出兩次的 tick。工作要分得平均：大的數字比較慢，照前後半切的話，一條會先做完在等。
  - **常見錯誤**：只用一般變數當鎖；在只有一顆 CPU 的機器上空轉等鎖，把自己的時間片燒光；條件變數用 `if` 不用 `while`；放鎖時不管有沒有人等都進 kernel；每數到一個就搶一次鎖，兩條比一條還慢；兩個計數器擠在同一條快取線上，看起來各算各的，其實一直互搶；`fork` 時別條正拿著 `malloc` 的鎖，子行程裡那把鎖永遠不會放。
  - **驗收**：兩條各加一百萬次，不加鎖會少、加鎖每次都對；沒有人搶的 mutex，拿放一萬次，一次 system call 都不多（kernel 數）；搶不到的是 blocked，不佔 CPU；生產者與消費者用條件變數跑 10 萬個，不漏、不重；`-smp 2` 時 PRIMES 用 2 條明顯比 1 條快（門檻開工時量，Step 42 的兩個行程是 54 → 27 個 tick），`-smp 1` 時答案一樣、時間差不多；全部重複 20 次。
  - **決策（PR #120）**：
    - 鎖放在新的 `user/lock.c`，不放 `user/thread.c`：`malloc` 要用鎖，可是用 `malloc` 的程式不一定開執行緒。
    - system call 42 `futex_wait`、43 `futex_wake`，都不拿大鎖。看值與排進 queue 拿著同一把小鎖。queue 有 16 條，照位址分；醒的只有同一個行程、同一個位址的。
    - mutex 三種值（0 沒人、1 有人、2 可能有人在等）；條件變數是一個號碼加「幾個人在等」，要拿著同一把 mutex 才能叫人；semaphore 是份數加「幾個人在等」。
    - 搶不到就去睡，不先空轉。一顆 CPU 的機器上空轉一定是白費的，兩顆以上時鎖裡面很短的事會因此慢一些。
    - `sysinfo` 多一格：這一條執行緒叫過幾次 system call。「沒有人搶就不進 kernel」是數出來的。
    - PRIMES 每段 500 個數，誰有空誰拿下一段，拿一段是一條原子指令；每一條自己數自己的，最後才加。
  - **和上面的預計不同**：兩條各加一百萬次、不加鎖，少掉的次數看運氣；主機很忙的時候，兩顆 CPU 沒有真的同時跑到，就一次都不少。測試最多試 50 輪，有一輪少了就算。
  - **留給以後**：futex 沒有期限，所以 `cond_wait` 也沒有；`fork` 之後共用的頁上不能用；沒有 `pthread_atfork` 那種東西，好幾條執行緒的程式 `fork` 之後只能馬上 `exec` 或 `exit`。
  - **驗收結果（PR #120）**：兩條各加一百萬次，不加鎖剩 100 萬到 124 萬，加鎖三輪都是 200 萬；一個人拿放一萬次（加上條件變數與 semaphore），kernel 數到 0 次 system call；搶不到的是 blocked，前後只進 kernel 兩次；生產者與消費者 10 萬個，不漏、不重；兩條用條件變數輪流 2 萬次。PRIMES 在 4 顆 CPU 上，1、2、4 條是 32、16、8 到 11 個 tick；一顆 CPU 時三次都差不多，答案一樣。`-smp 1`、`2`、`4` 都過，各重複 20 次。故意弄壞 16 個地方，都有測試變紅。自審時改掉 semaphore 加一之後又回頭看自己的問題（記憶體可能已經還掉了），空隙只有一條指令，寫了 20 萬次的測試也撞不到，所以沒有測試守著，只有註解。payload 159836 bytes（替身），上限 163840：**只剩 4 KB，#52 一開始就要把 `KERNEL_SECTORS` 調大**。


## 階段十四（選修：圖形畫面）

> 2027-01-01 排定，隔天開工。之前的畫面是 80×25 格文字，每一格只能放一個字。這個階段換成 1024×768 個像素，加上滑鼠與視窗，目標是桌面上有兩個視窗：一個裡面是 shell，另一個裡面的東西在動，兩個都能用滑鼠拖。四個階段裡份量最大的是這一個。
> 順序：先點亮像素（#52），再收滑鼠與按鍵（#53），在一個程式裡把視窗疊起來（#54），再讓別的程式也能開視窗（#55），最後把 shell 放進視窗（#56）。不靠階段十二、十三。
>
> **兩個先決定的事**：
> - **平常還是文字模式，打 `desk` 才換成圖形，結束就換回來。** `make run-curses` 只畫得出文字：QEMU 在圖形模式時，curses 只顯示一行「1024 x 768 Graphic mode」。開機測試也不用跟著變慢。要看圖形得用新的 `make run-gui`（QEMU 自己開視窗；沒有桌面的機器改用 VNC）。
> - **kernel 不畫圖。** 它只做三件事：換模式、把顯示記憶體交給一個程式、把滑鼠與按鍵交給它。畫字、畫視窗、誰疊在誰上面，都在 ring 3。和階段六把 shell 搬出去是同一個理由。
>
> **硬體**（讀 QEMU 8.2.2 的文件與原始碼，推論）：pc 機型預設的顯示卡是 Bochs 相容的 1234:1111，#29 的裝置清單裡已經看得到。解析度用 I/O port 0x1CE、0x1CF 設定，不用回 real mode 呼叫 BIOS；顯示記憶體 16 MB，位址在它的 BAR0。這套介面只有模擬器有，真的機器要在開機時用 BIOS 的 VBE，這裡不做。
>
> **無頭驗證**：monitor 的 `screendump` 把畫面存成圖檔，`mouse_move`、`mouse_button` 模擬滑鼠，都能寫進現在的按鍵檔。主機上一支只用標準函式庫的 `scripts/screen-check.py` 看指定的點是什麼顏色、指定的地方是什麼字。不要整張圖比對：差一個像素就紅，看不出哪裡錯。

- [x] **PR #52 — 點亮像素：圖形模式與 framebuffer**　`L`
  - **三大觀念**：①framebuffer：畫面就是一塊記憶體，一個像素 4 bytes，位址是 `y × 一列幾 bytes ＋ x × 4`　②字也是畫出來的：字型是一張 8×16 的點陣，文字模式只是顯示卡替你做了這件事　③裝置的記憶體不是 RAM：可以映射給程式，但不能配出去、不能搬走、不能還
  - **設計**：
    - `pci.c` 找到顯示卡。`screen_open(&資訊, 字型)` 換成圖形模式、回一個 fd：資訊裡是寬、高、一列幾 bytes；字型是 256 個字、每個 16 bytes，在換過去之前從顯示卡裡讀出來（文字模式的字型放在 VGA 的 plane 2），所以 repo 裡不用放字型檔。同一時間只准一個人開（`-EBUSY`）。
    - **用 fd 代表畫面**：`mmap(fd)` 拿到顯示記憶體，關掉最後一個 fd 就換回文字。程式結束、被殺都會自動關 fd，所以不會卡在圖形模式裡。
    - **映射裝置要一種新的 VMA**：現在的 `mmap` 只收檔案與空的記憶體。這種頁不算進答應的頁數、不搬到 swap、拿掉時不還給 PMM。`pd_fork` 遇到不歸 PMM 管的頁框會當成失敗，不改的話，開著畫面的程式就不能 `fork`。
    - **換回文字要還原的比想像多**（讀原始碼，推論）：進圖形模式時顯示卡會清掉顯示記憶體，文字、字型都在裡面，也會改幾個 VGA 暫存器，離開時不會自己改回來。所以暫存器、字型、文字都要先存再寫回。
    - **圖形模式時 kernel 的字去哪裡**：那時寫 0xB8000 沒有作用。`vga.c` 改成在 RAM 留一份 80×25 的文字，印字先寫這一份，文字模式時才也寫到螢幕，換回來時整份畫上去。PANIC 要先換回文字再印，不然看到的是一張不動的圖。
    - **GFX.ELF**：畫漸層、方塊與一行字，等一個鍵，結束。
  - **常見錯誤**：把一列的 bytes 數當成寬 × 4（通常一樣，不一樣時整張圖歪掉）；顏色的順序反了，紅的變藍的；畫到畫面外面，寫進下一列或 #PF；忘了 PCI 的記憶體空間要打開；用 `pmm_free_frame` 還顯示記憶體的頁；切換的中途有別人在印字；換回來之後字型是壞的，每個字都變成方塊。
  - **驗收**：`screendump` 的幾個點顏色對、那一行字認得出來；結束之後再拍一張，和開圖形之前的文字畫面一樣，中途別的行程印的字也在；開著畫面 `fork` 沒有問題；寫壞指標被結束、`kill`、Ctrl+C，三種都回得到文字；第二個人開回 -16；沒有這張卡（`-vga none`）時 `screen_open` 回錯誤，其他照常；頁框與承諾的頁數回到原本。手動：`make run-gui` 用眼睛看。
  - **決策（PR #122）**：
    - 先搬家：`KERNEL_SECTORS` 320 → 448（160 → 224 KB）、`FS_SECTORS` 528 → 1024（264 → 512 KB，FAT 兩份各 3 個磁區，997 個 cluster）。997 還是三位數又是質數，所以 `NOTES.TXT` 的大小與配 cluster 的規則都不用動。
    - `screen_open` 是 44 號，畫面是 fd 的一個種類（`FILE_SCREEN`）。`mmap` 一定要給 `MAP_SHARED`。這種頁在 PTE 用 bit 11 做記號（`PG_DEVICE`），那個位元在 P = 0 時是「在 swap 區」。
    - 存的暫存器是 SEQ 5 個、GFX 9 個、CRTC 25 個，全部存、全部還原，不去記 QEMU 改了哪幾個。
    - 畫圖的小函式在 `user/draw.c`：一塊畫布（起點、寬、高、一列幾個像素）加上長方形與字，之後畫在視窗裡也用它。
    - 測試的字型由 `gfx font` 印到序列埠，`scripts/screen-check.py` 拿它認畫面上的字。文字模式的畫面是顯示卡自己畫的，認得出來就證明讀對了。
    - CI 拆成兩個 job 同時跑：和 CPU 有幾顆有關的搬到 `smp`。裝工具鏈的步驟搬到 `.github/actions/toolchain`，兩邊共用。
  - **和上面的預計不同**：「開圖形之前與之後的文字畫面一樣」做不到字面上的一樣（多印了幾行，游標一直在閃），改成更嚴的一種：把序列埠的紀錄當成 80×25 的終端機重印一次，和畫面一格一格比。停機的測試用 monitor 的 `nmi`，不用改 kernel。
  - **測不出來的**：拿掉映射時少看 `PG_DEVICE`，PMM 本來就不收自己沒管過的頁框；少標 `PG_SHARED`，`fork` 之後寫的時候會多一次 #PF，發現沒有別人就改回可寫。兩個都沒有壞處，留著是因為意思比較清楚。
  - **驗收結果（PR #122）**：畫面上 20 項都對，`-smp 1`、`2`；四種離開的方式（結束、Ctrl+C、寫壞指標、`kill`）與停機，文字畫面都一格不差；沒有顯示卡時回 -19，其他照常；頁框與 heap 回到原本。故意弄壞 18 個地方，16 個有測試變紅。自審時改掉停機的一條路：兩顆 CPU 時，一顆停機、另一顆的程式還在畫，剛換回來的文字被像素蓋掉（25 列有 23 列是亂的）。現在先讓別顆停住（`smp_halt_others`）再換。payload 163036 bytes（替身），上限 229376。沒有在真的螢幕或 `make run-gui` 看過。

- [x] **PR #53 — 滑鼠，與按下、放開都看得到的按鍵**　`M–L`
  - **三大觀念**：①滑鼠只說「動了多少」，不說「在哪裡」：位置是自己加出來的，要自己夾在畫面裡　②一件事拆成三個中斷：每個 IRQ12 只給 1 個 byte，湊滿三個才是一次移動，少一個就全部錯位　③事件：輸入不只是字，還有「按下」「放開」「移動」，要照發生的順序排在同一條佇列
  - **設計**：
    - 新檔 `kernel/mouse.c`：經過 8042 的第二個埠打開滑鼠（0xA8 開埠、設定檔打開 IRQ12、0xD4 加 0xF4 叫它開始回報），IRQ12 收。第一個 byte 的 bit 3 永遠是 1，用它發現錯位、重新對齊。往上是正的，和畫面的 y 相反。這是繼網卡之後第二個在從 PIC 上的裝置。
    - **和鍵盤共用一個 port**：兩種 byte 都從 0x60 出來，靠狀態的 bit 5 分。現在的 `keyboard_irq1` 看到滑鼠的 byte 是讀掉、丟掉。兩個 handler 都要能收對方的 byte，不能丟。初始化時一問一答，鍵盤的中斷要先關著，不然回答被它讀走。
    - `read(畫面的 fd)` 給的是事件：種類、按鍵或按鈕的編號、按下或放開、滑鼠動了多少。圖形模式時按鍵全部走這裡，不進主控台，Ctrl+C 也不變成 signal；方向鍵這類 0xE0 開頭的鍵這時要認得（現在是略過的）。#52 的 GFX.ELF 是從主控台等按鍵的，要跟著改成讀事件。沒讀的移動可以合併，按下與放開不能丟。
    - **留一條逃生的路**：圖形程式當掉時，鍵盤已經不歸 shell 管了。kernel 保留一個組合鍵（例如 Ctrl＋Alt＋Backspace）直接結束拿著畫面的程式。
    - **PAINT.ELF**：按著左鍵畫線、換顏色。游標也是程式自己畫的：先存下面的像素，移走時放回去。
  - **常見錯誤**：等 8042 時沒有上限，沒有滑鼠的機器開不了機；把移動量當成有號的 8 位元（正負號在第一個 byte 裡）；用中斷裡的變數當座標、讀到一半被改；畫圖時沒先拿開游標，把游標也畫進圖裡；移動太快時兩點之間是空的（要連成線）；設定檔寫回去時把鍵盤的翻譯或中斷關掉。
  - **驗收**：`mouse_move` 加 `mouse_button` 畫一條線，`screendump` 看得到，游標移走之後底下沒有留痕跡；先往左上移很多，位置停在 (0, 0)，之後的座標才算得準；一邊動滑鼠一邊打字，字一個都不少；故意少收一個 byte，三次之內對齊回來；沒有人讀時佇列滿了，按下與放開仍然成對；組合鍵結束得掉死迴圈的圖形程式，回到 shell。

  - **決策（PR #123）**：
    - 讀 port 0x60 的只有一個地方：IRQ1 與 IRQ12 用同一個 handler（`keyboard_irq`），一次讀到空，照 bit 5 分給 `keyboard_byte` 或 `mouse_byte`。
    - 事件在 `kernel/input.c`：一件 8 bytes，佇列 256 件。最後一件也是移動就併進去；收下一個「按下」就替它的「放開」留一格，沒有兩格就不收，那個鍵的「放開」也不說。`read` 一次最多給 16 件。
    - 0xE0 開頭的鍵，號碼加 0x80。按著不放的重送是另一種（`EV_AGAIN`）。Pause 鍵沒有放開，整個略過。
    - 對齊用兩個辦法：開頭的 bit 3 一定是 1、bit 6 與 7 不會同時是 1；上一個 byte 已經過了 3 個 tick 就從頭算。
    - 打開滑鼠之前先停掉鍵盤那個埠（0xAD）：按鍵碼和 8042 的回答分不出來。打不開就全部還原，把第二個埠關掉。
    - 逃生鍵是 Ctrl＋Alt＋Backspace，送 SIGKILL 給**每一個**拿著畫面的行程（fd 或映射），不是只有打開的那一個。
    - 換模式的時候佇列清掉，主控台的 Shift 歸零。早就按著的鍵，重送與放開都不說，要放開再按才算。
  - **和上面的預計不同**：一邊動滑鼠一邊打字，在 QEMU 裡兩條中斷線不會真的搶，弄壞了測試也不紅。所以開機測試請 8042 假裝收到一個 byte（命令 0xD2、0xD3），再用另一條線的 handler 去收。
  - **驗收結果（PR #123）**：畫面上 28 項都對，`-smp 1`、`2`；沒有 8042 的機器（`-M pc,i8042=off`）照常開機。故意弄壞 29 個地方，27 個有測試變紅；另外 2 個（還原設定檔時清掉鍵盤的停用位元、最後再打開鍵盤）做的是同一件事，少一個沒關係。「沒有滑鼠的時候全部還原」QEMU 做不出這種機器，沒有測到。payload 170908 bytes（替身），上限 229376。滑鼠是 QEMU 模擬的，真的滑鼠沒有試過。

- [x] **PR #54 — 疊起來的視窗**　`M–L`
  - **三大觀念**：①合成：每個視窗各畫在自己的一塊記憶體，最後由一個人照前後順序疊成一張　②只重畫變過的地方：整張 3 MB，滑鼠動一下就全部重畫會卡　③焦點：鍵盤只有一個，按鍵要給哪一個視窗，是桌面決定的
  - **設計**：
    - **DESK.ELF**，這一步先自己開幾個示範的視窗，全部在一個程式裡，把疊圖的部分先做對。每個視窗：位置、大小、自己的像素、標題。視窗排成一串，前面的蓋住後面的。
    - 先在記憶體裡疊好（3 MB，用 `mmap` 要），再把變過的長方形抄到顯示記憶體：直接畫在畫面上會看到一層一層蓋上去的過程。
    - 變過的地方記成幾個長方形，太多就併成一個大的。移動視窗是兩塊：原本的地方與新的地方。
    - 按標題列拖、按任何地方就移到最前面並拿到鍵盤、右上角關閉。游標永遠最上面。
  - **常見錯誤**：長方形的右下角算不算在內，兩個函式想的不一樣，留下一條線；視窗拖到畫面外，裁切的時候負數變成很大的無號數；拖的時候每個事件都重畫（先把排著的事件全部看完再畫一次）；拖得太快，滑鼠跑出標題列就斷了；點到後面的視窗時，用的是畫的順序而不是反過來找。
  - **驗收**：三個視窗交疊，指定的點是最前面那個的顏色；拖走一個，底下的補得回來，和「從頭整張重畫」的結果每個像素都一樣（這是最有用的一項：同一個畫面用兩種方法算）；拖出四個邊界再拖回來；關掉中間的；打字只進有焦點的那一個；拖 100 次之後記憶體沒有變多；拖一下抄了幾個像素，數字印出來。

  - **決策（PR #124）**：
    - kernel 只動一件事：按鍵對照表搬到 `kernel/keymap.h`，`user/keys.c` 用同一份。本來排在 #56，先做。
    - 每個視窗的內容用 `mmap` 要一塊；疊的地方（`back`）3 MB，也是 `mmap`。最多 8 個視窗、8 塊變過的長方形。
    - 裁切不另外寫：把畫布換成要重畫的那一塊，`draw.c` 本來就不畫到畫布外面。
    - 包住兩塊的長方形不比兩塊加起來大，才併；格子用完就不挑，全部併。
    - F5 是給測試的：從頭整張疊一次，和畫面逐點比，印出視窗、位置、抄了幾個像素。F12 離開。
    - Caps Lock：進圖形模式時如果開著，kernel 補一次按下與放開，程式就記得對；在裡面按的，回到文字也算數。
    - `desk` 現在就是三個示範視窗；#55 起 `desk` 開真的程式，示範的改叫 `desk demo`。
  - **測不出來的**：格子用完那一條（同一次要有 9 塊分得很開的變化，三個視窗做不到），與「全部事件看完才畫」（少了只是變慢，畫面一樣）。
  - **驗收結果（PR #124）**：畫面上 29 項、逐點比 11 次都對，`-smp 1`、`2`；302×221 的視窗拖 10 點抄 68952 個像素（整張是 786432）；拖 100 次記憶體沒有變多。故意弄壞 18 個地方，16 個有測試變紅。在 `make run-gui` 裡用手拖沒有試過。

- [x] **PR #55 — 別的程式也能開視窗**　`L`
  - **三大觀念**：①大的資料用共用記憶體、小的通知用 pipe：像素不該在行程之間抄來抄去　②`poll`：同時等好幾個 fd，哪一個先有東西就先處理哪一個　③不能相信對方：視窗是別的程式畫的，它可能當掉、亂寫、或永遠不回答，桌面不能跟著壞
  - **設計**：
    - **`shm(大小)`** 回一個 fd，`mmap` 它的人看到同一份頁。現在的 `MAP_SHARED` 只有 `fork` 出來的父子才共用得到，`exec` 換了位址空間就沒有了；fd 則會跟著過 `exec`。頁框由這個物件拿著，最後一個 fd 與最後一個映射都走了才還。
    - **`poll(清單, 幾個, 最多等多久)`**：kernel 現在一個 task 只能睡在一條 wait queue 上。最簡單的做法是多一條大家共用的 queue，任何 fd 變成可讀就叫醒全部，各自重看一遍自己的清單。等待的人不多，夠用了。pipe、畫面、主控台、socket 都要能問「現在讀得到嗎」。
    - **約定**：桌面 `fork`、`exec` 一個程式，讓它的 fd 3 是事件（讀）、fd 4 是要求（寫）、fd 5 是它的像素。要求只有幾種：這一塊變了、改標題、結束。ring 3 的小函式庫 `user/win.c` 把這些包起來。每個行程的 fd 現在最多 8 個，要加大；`mmap` 的格子也是。**行程表也只有 8 格**（`MAX_PROCS`）：文字畫面的 shell、桌面、時鐘、兩個終端機與它們的 shell 就用掉 7 格，#56 還要在裡面跑管線，所以這一步就加大，`MAX_PDS` 與 `ps` 的上限（都是 16）一起看。
    - 程式結束，pipe 讀到檔尾，視窗就拿掉；程式不讀事件，pipe 滿了，桌面不能等它，移動的事件直接丟。
    - **CLOCK.ELF**：一個會動的視窗（轉動的指針），證明兩個程式真的各畫各的。
  - **常見錯誤**：桌面自己手上還留著給別人的那一端，永遠等不到檔尾；相信對方說的長方形，照著去讀到視窗外面；像素畫到一半就被拿去疊（先說「變了」才疊，說了之後不要再改同一塊，或多一份）；`poll` 看完清單到睡著之間漏掉叫醒；桌面寫 pipe 時 SIGPIPE；關掉視窗只拿掉畫面，程式還在背景跑。
  - **驗收**：兩個程式各一個視窗，互相蓋住、拖動，兩邊都一直在動；`kill` 其中一個，視窗消失、另一個不受影響；一個故意亂說長方形、一個故意不讀事件、一個畫到一半就當掉，桌面都還在；`shm` 在 `exec` 之後讀得到同一份；`poll` 等到時間到、等到資料、等到檔尾三條路都測；關掉桌面回到文字，所有的程式都結束，頁框與 heap 回到原本。

  - **決策（PR #125）**：
    - `shm` 建的時候就把頁框全部配好，映射走顯示記憶體那一條路（`PG_DEVICE`）：不數、不換出、不還，都由那個物件管。
    - `poll` 一條共用的 queue 加一個號碼；pipe 每次讀寫只看一個數字，沒有人在等就返回。可寫的意思是至少有 64 個空位，所以桌面寫一件事件（8 bytes）不會睡。
    - 要求只有兩種：這一塊變了、改標題。結束不用說，pipe 關了就知道。
    - 桌面收到「這一塊變了」就抄一份進自己的記憶體，疊的時候不看共用的那一塊：F5 從頭重畫要比得起來，對方之後怎麼亂寫也沒關係。
    - 鍵與滑鼠鈕的「放開」給收到「按下」的那個視窗，不是現在最前面的。
    - pipe 滿了：移動與按下可以丟，放開、Shift、Ctrl、Caps Lock 不行。桌面記著每個程式以為哪些鍵按著，和真的不一樣就補，塞不下就等它讀了（`POLL_OUT`）再補。Shift、Ctrl、Caps Lock 每個視窗都給，不管焦點在誰。
    - 行程表 24、page directory 48（行程的兩倍：`exec` 的時候新舊兩份同時在）、一個行程的 fd 32。`mmap` 的格子本來就有 24 格，沒有加。
    - `desk 名字:參數 …` 照順序開，沒有給就開時鐘；F2 再開一個。
  - **和上面的預計不同**：「兩顆 CPU 上漏掉叫醒」一開始寫的測試測不出來（縫太短，而且時間到的時候會再看一次，回傳值還是 1）。改成一次看 64 格、只有第一格會來，再看等了多久，拿掉那個判斷三十次內就漏掉五次。
  - **測不出來的**：用 Ctrl＋Alt＋Backspace 硬結束桌面之後，不讀事件也不畫圖的程式會留在背景，沒有處理。
  - **驗收結果（PR #125）**：畫面上 19 項都對，`-smp 1`、`2`；`poll` 在 `-smp 1`、`2`、`4`。故意弄壞 27 個地方，25 個有測試變紅。另外 2 個測不出來：硬結束桌面時只拿著共用記憶體的程式不該一起被結束（桌面一沒有，它們讀到檔尾也就結束了）；只有「放開鍵」塞不下的時候要記著（下一件事來了也會補）。 payload 174248 bytes（替身），上限 229376。在 `make run-gui` 裡用手開沒有試過。

- [x] **PR #56 — 視窗裡的 shell**　`L`（階段十四的目標 🎯）
  - **三大觀念**：①終端機是一個程式：讀按鍵、畫字、捲動，以前由 kernel 的主控台做的事，換成視窗裡的程式做　②pseudo-terminal：一對 fd，一頭給終端機、一頭給 shell，shell 那一頭看起來就像真的鍵盤與螢幕　③前景屬於終端機：Ctrl+C 送給誰，要看是在哪一個終端機按的
  - **設計**：
    - **為什麼兩條 pipe 不夠**：shell 用 pipe 也能讀寫，但是 Ctrl+C 送不到。現在前景的那一組是 kernel 裡的**一個**變數（`signal.c` 的 `foreground`），兩個終端機會搶。
    - `pty(fds)` 給一對 fd。程式那一頭和主控台一樣：讀得到字、寫得出去，有自己的前景；`tcsetpgrp` 改的是呼叫的人 fd 0 所在的那一個。終端機那一頭寫進 Ctrl+C，就送 SIGINT 給那個 pty 的前景。原本的主控台也變成同一種東西的一個，shell 不用改。
    - **TERM.ELF**：一個 80×25 的視窗，用 `poll` 同時等按鍵與 shell 的輸出；會換行、退格、捲動、清畫面。按鍵事件換成字的那張表和 kernel 的鍵盤一樣，抽出來共用一份。
    - 桌面開起來就有一個終端機與時鐘，還有辦法再開一個。
  - **常見錯誤**：終端機那一頭關了，shell 還在等，永遠不結束（要當成檔尾）；每來一個字就重畫整個視窗，`cat` 一個大檔要好幾秒；終端機與 shell 互相等對方把緩衝區讀掉；Ctrl+C 送給了桌面自己；子行程繼承了終端機那一頭，關不乾淨。
  - **驗收**：視窗裡打 `ls`、`cat notes.txt | wc`、`ping 10.0.2.2`，字認得出來；`loop` 按 Ctrl+C 只停自己那一個終端機的，另一個繼續；兩個終端機各在不同的目錄；關掉視窗，裡面的 shell 與它的子行程都結束；一邊跑 `ping` 一邊拖視窗，都不會停；在 `-smp 2` 也過；關掉桌面後文字畫面的 shell 還在，行程表、頁框、heap 回到原本。手動：在 `make run-gui` 裡用一用。

  - **決策（PR #126）**：
    - pty 是兩條環（打的字 256、要印的字 2048）加一個 `struct tty`；tty 裡只有前景的 pgid。真的鍵盤與螢幕也有一個（`console_tty`）。
    - 「我在哪個終端機」看 fd 0、1、2 有沒有 slave，不記在行程裡，所以沒有 session。
    - 終端機那一頭的 `write` 從來不睡，放不下就少收；Ctrl+C 不佔位子，環滿了也收。
    - 終端機那一頭關了，每一個拿著 slave 的行程都收到 SIGHUP（1 號），不只前景。
    - 退格、回顯還是 shell 自己做，和以前一樣。
    - 程式當掉的那一行印在主控台，圖形模式看不到，所以在 pty 裡的也印一行 `crashed: …` 到它的終端機。
    - `desk` 沒有參數就開時鐘與一個終端機；F1 再開終端機，F2 再開時鐘，畫面左下角有寫。
  - **和上面的預計不同**：「TERM 的按鍵表」在 #54 就做了。「一開始在文字主控台的 `desk` 裡打 Ctrl+C」不會停掉桌面：圖形模式時鍵盤只給事件，不送 signal。
  - **驗收結果（PR #126）**：畫面上 19 項、pty 的規則 11 條都對，`-smp 1`、`2`；`help` 一次桌面疊 30 次（每個字都畫是 750 次左右）。故意弄壞 21 個地方，全部有測試變紅。 payload 176584 bytes（替身），上限 229376。在 `make run-gui` 裡用手打沒有試過。


## 階段十五（選修：在系統裡寫程式）

> 2027-01-01 排定，2027-01-03 開工。到現在為止，myVibeOS 上的每一個程式都是在別的電腦上編好、放進映像檔的。這個階段做一個文字編輯器（#57）和一個小的 C 編譯器（#58、#59），目標是不離開 myVibeOS：打開編輯器寫程式、編譯、執行、改了再來一次。
>
> 編譯器的觀念大多和作業系統無關，但是最後一哩有關：它的產物是 `elf.c` 要收得下的檔案，用的是 `syscall_nr.h` 的號碼。這也是回頭檢查 loader 與檔案系統好不好用的機會。
>
> **不靠階段十二到十四**，想先做也可以。會互相影響的只有一處：階段十四先做完的話，#57 的游標控制與方向鍵，kernel 的主控台與 #56 的終端機兩邊都要有，而且要一樣。
>
> **不做的**：自己編自己（編譯器要先學會自己用到的每一種寫法，語言的範圍會大上好幾倍）、組譯器與連結器、最佳化、浮點數。做完 #59 之後，再看要不要往「自己編自己」走。

- [x] **PR #57 — 文字編輯器**　`L`
  - **三大觀念**：①控制碼：一般的字之間夾著「把游標移到第幾列第幾欄」這種指令，用 ESC 開頭，終端機看得懂　②編輯的是記憶體裡的一份，存檔才寫回去，所以「改過沒有」要自己記　③存檔要嘛全新、要嘛全舊：先寫到另一個檔，再用一個動作換過去
  - **設計**：
    - **主控台學幾個控制碼**（照 ANSI 的寫法）：移動游標、清到行尾、清畫面、反白。`vga.c` 現在只認得 `\n`、`\r`、`\b`、`\t`、`\f` 這幾個字。控制碼照樣送到序列埠，所以在真的終端機上看也會對。
    - **方向鍵與 Ctrl**：鍵盤的翻譯現在略過所有 0xE0 開頭的鍵，也不看 Ctrl（Ctrl＋S 讀到的是 `s`）。改成方向鍵、Home、End、PgUp、PgDn、Del 給 ESC 開頭的一串，Ctrl 加字母給 1 到 26。一個鍵變成好幾個字，`keyboard_getchar` 的介面要改。
    - **`rename(舊, 新)`** 一個 system call，同一個目錄裡，新的名字已經有檔案就換掉。整個動作放進日誌的一批（#39），斷電也只有換了或沒換兩種。#38 留下的「沒有 rename」在這裡補上。兩邊有一邊開著就 `-EBUSY`：開著的檔案是用「哪個目錄的第幾項」認的。
    - **EDIT.ELF**：`edit notes.txt`。每一行一塊記憶體；上下捲、長的行左右捲；最底下一列是檔名、行號、改過沒有。Ctrl＋S 存、Ctrl＋Q 離開（改過會再問）、Ctrl＋F 找。`edit 檔名 行號` 直接跳過去，#58 的錯誤訊息用得到。只重畫變過的行。
  - **常見錯誤**：`O_TRUNC` 之後才寫，寫到一半硬碟滿了，原本的也沒了；ESC 鍵與方向鍵開頭都是 ESC，一個要馬上反應、一個要等後面；最後一行沒有換行就多加一個；寫到右下角最後一格，畫面自己往上捲；Tab 在畫面上佔好幾欄，游標的欄與字的位置混在一起；Ctrl+C 沒有接，改了半天的東西直接不見；檔名太長，暫存檔的名字放不進 8.3。
  - **驗收**：按鍵檔打開、改一行、加一行、刪一行、存檔，關機之後主機上讀出來和預期的一樣，沒改的行一個 byte 都沒變；0 bytes、沒有結尾換行、有很長的行、500 行的檔案都開得了、不改就存也一樣；存檔的每一個寫入點斷電（`crash-test.py` 加一種），不是舊的就是新的；硬碟滿了存不進去，會說，原本的還在；monitor 的 `xp` 讀 0xB8000，游標與狀態列在對的地方；`rename` 換掉別的檔案之後，cluster 沒有漏。

  - **決策（PR #57）**：
    - 看懂控制碼的那一段是標頭檔 `kernel/ansi.h`，kernel 的主控台與 `TERM.ELF` 各自 `#include`；按鍵變成哪幾個 byte 也是一份（`kernel/keymap.h` 的 `key_text`）。兩邊一定一樣。
    - 只認得 `H`、`K`、`2J`、`7m`、`0m`，其他的收完就丟掉。`2J` 不動游標，照標準。
    - `keyboard_getchar` 的介面沒有改：一個鍵好幾個 byte 的時候，後面的留在驅動裡，下一次再給；`keyboard_ready` 與 Ctrl+C 都要顧到它。
    - Ctrl+C 之後 Ctrl 還按著：斷掉的那一刻抄下 Ctrl 的狀態，不當成放開（鍵盤只會重送最後按的那一個鍵，不會重送 Ctrl）。
    - `rename` 只在同一個目錄裡，別的目錄回 `-EXDEV`；目錄也可以換名字，但是不能換掉別人。shell 多一個 `mv`。
    - 暫存檔叫 `E<數字>.TMP`，和要存的檔案在同一個目錄；數字從 pid 開始，找一個還沒有人用的，所以不會蓋掉上次斷電留下來的。名字不行（超過 8.3）存不進去的時候，問一個新的名字，打的字不會丟。
    - 編輯器多一個 Ctrl+K 刪一列。檔尾不會自己加換行。
    - 程式不是正常結束的時候，shell 先送一次 `ESC[m`，免得停在反白。
  - **和上面的預計不同**：沒有。
  - **驗收結果（PR #57）**：隨機按鍵 2000 回，檔案、畫面、游標和 Python 寫的另一份一樣，亂寫的控制碼也是；QEMU 裡從 `0xB8000` 讀 6 次畫面、29 項都對，`-smp 1`、`2`；桌面的終端機 16 項；存檔在 107 個地方斷電都不是舊的就是新的。故意弄壞 29 個地方，全部有測試變紅（其中一處一開始測不到，補了一條開機測試）。 payload 179144 bytes（替身），上限 229376。在真的鍵盤上手打沒有試過。

- [x] **PR #58 — 編譯器的骨架：從原始碼到跑得起來的 ELF**　`L`（不可分割：少了任何一段，就沒有東西可以執行）
  - **三大觀念**：①三段：把字切成詞、照文法看懂、吐出機器碼；一邊讀一邊吐，不先建一棵樹也做得到　②把 CPU 當成一台只會堆疊的機器：每個運算都是「兩邊算好放堆疊、拿下來算、結果放 eax」，很慢，但是每一種運算式都用同一招　③往前跳還不知道要跳多遠：先空著，等知道了再回來填
  - **設計**：
    - **CC.ELF**：`cc hi.c hi.elf`，是一個 ring 3 的程式，用 `malloc`、讀寫檔案，kernel 不用改。一個檔案進、一個 ELF 出，沒有另外的組譯器與連結器，機器碼直接寫成 byte。
    - **這一步的語言**：只有 `int`；區域變數、加減乘除與餘數、比較、`&&`、`||`、`!`；`if`、`else`、`while`、`return`；函式、參數、遞迴；字串常數只能拿來傳。內建一個 `syscall(號碼, a, b, c)`，其他的都用它寫。看不懂的寫法要說「第幾行、看到什麼、原本等什麼」，不能默默編出錯的東西。
    - **產物**：自己吐出 `crt0.S` 做的那幾件事（拿 argc、argv，呼叫 `main`，結束）。程式與資料各一個 PT_LOAD，而且要從不同的頁開始：`elf.c` 不收兩段共用一頁的檔案（#34）。上限在 0x403E0000。
    - **怎麼知道編得對**：同一份原始碼，用 Step 0 的 gcc 編一份、用 CC 編一份，在 myVibeOS 裡各跑一次，印出來的要一樣。再用一支主機上的小程式亂數產生幾百個運算式，答案由 Python 算。CC 的原始碼也能在主機上編起來跑，壞掉時比較好抓。
  - **常見錯誤**：減法與除法兩邊拿反；除法之前沒有把符號延伸到 edx；呼叫函式時參數推的順序反了，或回來之後沒有把堆疊收回來；`&&` 左邊已經是假的，右邊還是算了；`a - b - c` 算成 `a - (b - c)`；區域變數的位移沒算到自己還推在堆疊上的東西；前面空著的跳躍忘了回來填，跳到位址 0；錯誤訊息的行號停在下一行。
  - **驗收**：費氏數列、遞迴的階乘、質數、九九乘法表，兩邊的輸出一樣；亂數運算式全部對（含負數、優先順序、除法往 0 取整）；主機上用 `readelf` 看產物沒有抱怨；20 種寫錯的程式各印出正確的行號、不產生檔案、不會當掉；空檔、切斷在一半的檔、超長的名字也不會當掉；編譯兩次的結果一個 byte 都不差。
  - **決策（2027-01-03）**：
    - 結果永遠在 eax；區域變數與參數都從 ebp 算。參數從**左邊**開始推，和 gcc 相反：只讀一遍，這樣不用把參數的機器碼存起來再倒過來。代價是不能和 gcc 編的 `.o` 連在一起，這裡本來就沒有連結器。
    - 字串放在固定的 0x40100000，和程式離 1 MB：吐 `mov $字串, %eax` 的時候不用知道程式多長。中間沒有人碰的頁不花記憶體。
    - 括號與大括號合起來最多 100 層：編譯器自己也是遞迴的，堆疊只有 64 KB。
    - 產物的名字以 `.c` 結尾就拒絕：`cc a.c b.c` 忘了寫產物，不能把 `b.c` 蓋掉。其他名字的原始檔靠「讀完不關」：開著的檔案刪不掉也清不掉（-EBUSY）。
    - 上一次的產物在編譯之前就先刪掉：編不出來的話，不會跑到舊的。
    - 函式走到最後都沒有 `return`，回 0。
  - **和上面的預計不同**：
    - 程式與字串各一段，沒有「資料」那一段：這一步還沒有全域變數。
    - 亂數測試不只運算式，是整個程式（函式、`if`、`while`、大括號裡的變數）。在主機上直接跑它吐出來的機器碼，不用 QEMU：開頭把 system call 的號碼換成 Linux 的、把兩段在檔案裡對齊就好。
  - **驗收結果**：費氏數列、階乘、質數、九九乘法表等 7 個程式，在 myVibeOS 裡和 gcc 編的印得一樣，加上 12 個亂數程式與一個 90 層括號的，`-smp 1`、`2` 都是 20 個全對，編譯一共 0.3 到 0.4 秒。主機上 400 個亂數程式全對，43 種寫錯的程式行號都對、不留下檔案；弄壞的 3200 份原始碼沒有讓它當掉，`readelf` 沒有抱怨。同一份編兩次一模一樣。硬碟在一半滿了會說，也不留下半個產物。故意弄壞 28 個地方，第一輪 25 個有測試變紅，補了「先宣告後寫」「沒有 return」「硬碟滿了」三種測試之後全部都紅。

- [x] **PR #59 — 夠用的編譯器：在 myVibeOS 裡寫、編、跑**　`L`（階段十五的目標 🎯）
  - **三大觀念**：①型別決定「一步有多大」：`char *` 加 1 是 1 個 byte，`int *` 加 1 是 4 個　②位址與值：同一個名字放在 `=` 左邊要的是位址、放在右邊要的是內容　③函式庫不是魔法：`puts` 也是用同一種語言寫的，編譯器只認得 `syscall`
  - **設計**：
    - **加上**：`char`、指標、陣列、全域變數與初始值、`for`、`break`、`continue`、`++`、`+=` 這類、字元常數、`sizeof`、`/* */` 與 `//`、只換成數字的 `#define`。**不加**：`struct`、`switch`、函式指標、`#include`、`unsigned`。這張表在開工時對照現有的小程式再定一次。
    - `cc 檔1 檔2 … 產物` 照順序當成一份編，所以函式庫就是另一個原始檔：`LIB.C` 放 `puts`、`putd`、`open`、`read` 這些，原始碼就在硬碟上，`cat` 得到。
    - 程式多了、原始碼也要放，檔案系統這時多半要先調大。
    - `fs/` 附幾個範例，其中一個是簡化過的 `wc`：和原本那個 `WC.ELF` 對同一個檔案，答案要一樣。
    - 整條路走一遍：`edit hi.c` → `cc lib.c hi.c hi.elf` → `hi`，錯了就照行號回去改。行號要是原本那個檔案的，不是接在一起之後的。
  - **常見錯誤**：`char` 讀出來沒有延伸成 `int`，高位元是垃圾；指標相減忘了除以大小；陣列的名字當成變數，讀到的是第一格的內容；區域陣列太大，超過 64 KB 的堆疊；全域變數沒有初始值卻寫進檔案，產物大了好幾倍（應該是 .bss）；字串常數放在可寫的段，或改它時 #PF 卻看不懂為什麼；`#define` 把字串裡面的字也換掉。
  - **驗收**：按鍵檔從頭走一遍「寫、編、跑、改、再跑」；簡化的 `wc`、氣泡排序、字串反轉、用 `fork` 與 `wait` 的小程式，和 gcc 編的輸出一樣；指標與陣列的亂數測試；一個寫壞指標的程式只結束自己；編譯一個 500 行的檔案要多久印出來；重開機之後編好的程式還在、照樣跑；結束後頁框與 heap 回到原本。手動：自己寫一個小遊戲試試看。
  - **決策（2027-01-03）**：
    - 語言的表（對照現有的小程式定的）：`int`、`char`、`void` 與它們的指標；一維陣列；全域變數可以有初始值（數字、字串、`{ … }`）；`if else while for break continue return`；`+ - * / % & | ^ ~ << >> ! && ||`、比較、`= += -= *= /= %= &= |= ^= <<= >>=`、`++ --`（前後都可以）；`sizeof`、轉型、字元常數、十六進位、`\n \t \r \b \0 \033 \x1b`；`/* */`、`//`；`#define 名字 數字`。**不支援**：`struct union enum typedef`、`switch do goto`、`?:`、逗號運算、函式指標、二維陣列、`unsigned short long static const extern`、浮點數、`#include`、區域陣列的初始值。用到會說「不認得」或說原因。
    - 型別是一個數字，每多一個 `*` 加 4。指標和整數不能互放（0 可以），要寫轉型；不同的指標也不能，`void *` 例外。檢查比 gcc 的預設嚴格。
    - `LIB.C` 放根目錄、範例放 `/SRC`。函式庫有 `puts putc putd getc getline strlen strcmp atoi open creat append read write close unlink fork wait sleep getpid sbrk alloc random exit`。沒有 `printf`：參數個數不一定的函式這個編譯器寫不出來。
    - 一個式子裡等著右邊的運算最多 400 個：十級優先順序，每一層括號可以有十個在等，光數括號的話編譯器自己的 64 KB 堆疊會先用完。
    - 一個函式的區域變數最多 48000 bytes，超過就說要改成全域的（堆疊一共 64 KB）。
    - 原始檔先全部打開，編完才關；產物剛好是其中一個的話，kernel 會說 -EBUSY。
  - **和上面的預計不同**：
    - **檔案系統沒有調大**：編譯器 31 KB、原始碼 7 KB，還有 350 個左右空的 cluster（175 KB）。一個編好的程式 3 到 4 KB。要放得下幾十個再調。
    - 多支援了位元運算、十六進位與 `\033`：寫遊戲時清畫面、移動游標用得到。
    - 測試用的硬碟（`build/cc.img`）才有亂數程式與五百行的那一個，平常的映像只有 `LIB.C` 與六個範例。
  - **驗收結果**：用按鍵檔在編輯器裡打一支有陣列、指標、`for` 的程式，編譯說 `sum.c` 第 8 行參數個數不對，照行號回去改兩個地方，再編、再跑，答案對；關機再開，`sum` 與自己編的 `wc` 還在、照樣跑。附的 `HELLO`、`WC`、`SORT`、`REVERSE`、`FORK` 和 gcc 編的印得一樣，`GUESS` 用按鍵檔玩過幾步；自己編的 `wc` 和 `WC.ELF` 對 `notes.txt` 都是 30 335 1600。連 13 個亂數程式與兩個巢狀很深的，一共 28 個全對，`-smp 1`、`2`。主機上 400 個亂數程式（陣列、指標、`char`，最後每一格記憶體都比）全對，100 種寫錯的程式行號與訊息都對。484 行的程式在 QEMU 裡編 50 到 70 ms。指標寫到別人的位址、改字串常數、停不下來的遞迴，都只結束自己。結束後頁框與 heap 回到原本。故意弄壞 29 個地方，全部有測試變紅（一個是補了測試之後）。手動寫一個小遊戲沒有做。

---

> 參考資料：OSDev Wiki、JamesM's Kernel Tutorial、Bran's Kernel Development
