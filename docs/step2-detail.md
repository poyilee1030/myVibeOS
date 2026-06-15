# Step 2 詳解 — Bootloader 從磁碟載入 Stage 2

> 本文詳解 vibeOS 的第二個里程碑：讓 bootloader 學會用 BIOS `int 0x13`
> 把磁碟上「第一個磁區之外」的程式（Stage 2）讀進記憶體並跳過去執行。
> 對應檔案：`boot/boot.S`（Stage 1）、`boot/stage2.S`、`boot/stage2.ld`、`Makefile`。

---

## 0. 為什麼需要這一步？

Step 1 的 bootloader 只有 512 bytes，開機印一行字就停機。但問題很現實：

> **真正的 kernel 一定大於 512 bytes，塞不進唯一的開機磁區。**

所以 bootloader 的真正職責不是「當作業系統」，而是當**第一棒**：
用 BIOS 提供的磁碟服務，把後面更大的程式從磁碟搬進記憶體，再把控制權交出去。

這個「後面更大的程式」這一步先用一個小小的 **Stage 2** 代打（仍是 real-mode 組語），
等 Step 3、4 才會把它換成「切到 Protected Mode + C 寫的 kernel」。

```
磁碟佈局                         記憶體（開機後）
┌─────────────┐ 磁區1            0x7C00 ┌──────────────┐
│ boot.bin    │ ──BIOS自動載入──▶       │ Stage 1      │ 512B
│ (Stage 1)   │                         ├──────────────┤
├─────────────┤ 磁區2            0x7E00 │ Stage 2      │ ← Stage 1 用 int 0x13
│ stage2.bin  │ ──int 0x13──────▶       │ (1024B/2磁區)│   讀進來，再 ljmp 跳入
│ (Stage 2)   │ 磁區3                    └──────────────┘
└─────────────┘
```

---

## 1. 三大核心觀念

### ① `int 0x13` — BIOS 磁碟服務

跟 `int 0x10`（螢幕）一樣，`int 0x13` 也是用 `AH` 選功能：

| 功能 | AH | 用途 |
|------|----|------|
| Read Sectors | `0x02` | 把磁區從磁碟讀進 `ES:BX` 指向的緩衝區 |
| Reset Disk System | `0x00` | 重置磁碟控制器（讀取失敗時先重置再重試）|

**AH=02h（讀磁區）的暫存器約定：**

| 暫存器 | 意義 |
|--------|------|
| `AH` | `0x02` |
| `AL` | 要讀的磁區數量 |
| `CH` | 磁柱(cylinder) 低 8 位 |
| `CL` | bit0-5 = 磁區號(sector, **1-based**)；bit6-7 = 磁柱高 2 位 |
| `DH` | 磁頭(head) |
| `DL` | 磁碟號碼 |
| `ES:BX` | 讀進來要放的記憶體位址 |
| **回傳** | 成功 → CF=0、AL=實際讀到的磁區數；失敗 → **CF=1**、AH=錯誤碼 |

> 🔑 **一定要檢查 Carry Flag (CF)**。磁碟是機械/模擬裝置，讀取可能暫時失敗；
> 正確做法是「失敗 → 重置(AH=00h) → 重試」，重試數次仍失敗才報錯。

### ② CHS vs LBA 定址

磁碟上的磁區有兩種定位方式：

| 方式 | 說明 | 用在 |
|------|------|------|
| **CHS** | 用 磁柱(Cylinder)/磁頭(Head)/磁區(Sector) 三個座標 | `int 0x13` AH=02h（傳統、相容性最好）|
| **LBA** | 把磁碟看成一條線性陣列，用單一編號 0,1,2,… | `int 0x13` AH=42h（擴充功能，支援大磁碟）|

本步驟用最經典的 **CHS（AH=02h）**。兩者的換算公式：

```
LBA = (C × 每磁柱磁頭數 + H) × 每磁軌磁區數 + (S − 1)
```

**為什麼我們不用擔心磁碟幾何（geometry）？**
我們只讀「第一條磁軌」：`C=0, H=0`。代進公式：

```
LBA = (0 × ? + 0) × ? + (S − 1) = S − 1
```

幾何參數全被乘上 0 消掉了！所以 `C=0,H=0,S=2` 永遠等於 LBA 1（第 2 個磁區），
與磁碟被認定成什麼幾何無關。這就是為什麼一顆只有 1536 bytes 的小映像也能正確讀取。

> ⚠️ 磁區號是 **1-based**：磁區 1 是 bootloader 自己，所以 Stage 2 從 **磁區 2** 開始。

### ③ 開機磁碟號碼由 BIOS 放在 `DL`

BIOS 跳進 `0x7C00` 時，會把「這次從哪顆磁碟開機」的號碼放在 `DL`：

- 硬碟通常是 `0x80`、`0x81`…
- 軟碟是 `0x00`、`0x01`…

**千萬不要寫死 `0x80`**。直接用 BIOS 給的 `DL`，程式才能同時支援從硬碟或軟碟開機。
做法是進入點一開始就把 `DL` 存進記憶體變數 `boot_drive`，之後讀磁碟時再拿出來用。

---

## 2. 逐段解析 `boot.S`（Stage 1）

### 2-1 可調參數
```asm
.set KERNEL_SECTORS, 2      # 要讀幾個磁區（Stage2 目前佔 2 個）
.set START_SECTOR,   2      # 從磁區 2 開始（磁區 1 = 本 bootloader）
.set LOAD_SEG,       0x0000 # 載入位址的段
.set LOAD_OFF,       0x7E00 # 載入位址的偏移（緊接 bootloader 之後）
```
把這些抽成常數，之後 kernel 變大只要改 `KERNEL_SECTORS`。

### 2-2 保存開機磁碟號碼
```asm
_start:
    cli
    xorw  %ax, %ax
    movw  %ax, %ds          # DS = 0（之後 boot_drive 才能正確定址）
    movw  %ax, %es
    movw  %ax, %ss
    movw  $0x7C00, %sp
    sti
    movb  %dl, boot_drive   # ★ 保存 BIOS 給的磁碟號碼
```
- 為什麼能先設區段再存 `DL`？因為設定 `DS/ES/SS/SP` 的指令都不會碰到 `DL`，
  此刻 `DL` 仍是 BIOS 的原值。先把 `DS` 設成 0，`boot_drive` 這個記憶體變數才指得對。
- 為什麼要存進記憶體？之後呼叫 `int 0x10`、`int 0x13` 都可能弄髒暫存器；存進 RAM 最保險。

### 2-3 設定緩衝區並讀取（含重試）
```asm
    movw  $LOAD_SEG, %ax
    movw  %ax, %es
    movw  $LOAD_OFF, %bx    # ES:BX = 0x0000:0x7E00 ← 讀進來放這裡

    movb  $3, retry_count   # 最多試 3 次
read_retry:
    movb  $0x02, %ah        # 讀磁區
    movb  $KERNEL_SECTORS, %al
    movb  $0, %ch           # 磁柱 0
    movb  $START_SECTOR, %cl# 磁區 2
    movb  $0, %dh           # 磁頭 0
    movb  boot_drive, %dl   # 磁碟號碼
    int   $0x13
    jnc   read_ok           # CF=0 → 成功

    decb  retry_count
    jz    read_fail         # 試完還是失敗 → 放棄
    xorb  %ah, %ah          # AH=00h：重置磁碟
    movb  boot_drive, %dl
    int   $0x13
    movw  $LOAD_OFF, %bx    # 保險：重設 BX 再試
    jmp   read_retry
```
- `jnc`（Jump if No Carry）就是在檢查 ②提到的 Carry Flag。
- 讀 2 個磁區 = 1024 bytes，落在 `0x7E00 ~ 0x8200`，**沒有跨越 64KB 段邊界**（下一個邊界在 0x10000），安全。

### 2-4 跳進 Stage 2
```asm
read_ok:
    movw  $msg_ok, %si
    call  print_string
    ljmp  $LOAD_SEG, $LOAD_OFF   # far jump：同時設 CS=0、IP=0x7E00
```
用 **far jump** 同時設定 `CS` 與 `IP`，乾淨地把執行流交給 0x7E00 的 Stage 2。

### 2-5 可重用的字串輸出副程式
```asm
print_string:
    pusha                  # 保護所有暫存器，呼叫端不必擔心被破壞
1:  lodsb
    testb %al, %al
    jz    2f
    movb  $0x0E, %ah
    movw  $0x0007, %bx
    int   $0x10
    jmp   1b
2:  popa
    ret
```
因為現在要印好幾條訊息，把印字邏輯抽成可 `call` 的副程式（`1:`/`2:` 是 GAS 的數字區域標籤，`1b`=往回、`2f`=往前）。

---

## 3. `stage2.S` — 怎麼證明「真的讀了不只一個磁區」？

關鍵技巧在這兩行：
```asm
.org 512                   # 把位置計數器推進到 offset 512（Stage2 的第 2 個磁區）
msg_sector2:
    .asciz "Stage2: this text lives in the 2nd sector -> multi-sector read OK!\r\n"
```

- `.org 512` 強制把 `msg_sector2` 這個字串放在 Stage 2 的**第二個磁區**（offset 512 起）。
- 如果 Stage 1 只讀了 1 個磁區，這塊記憶體會是全 0，`s2_print` 一進去就遇到 null、什麼都印不出來。
- 所以——**螢幕上能看到這行字，就證明多磁區讀取確實成功**。

Stage 2 進來時 `CS=0`、`DS/ES/SS=0`、`SP` 仍是 Stage 1 設好的 `0x7C00`（堆疊向下長，不會踩到 0x7E00），可直接沿用。

---

## 4. `stage2.ld` — 為什麼連結在 `0x7E00`？

```ld
SECTIONS {
    . = 0x7E00;
    .text : { *(.text) *(.rodata) *(.data) *(.bss) }
}
```
Stage 1 把 stage2 載到實體 `0x7E00` 後跳進去，所以 stage2 內所有標籤（`msg_hello`…）
都必須以 `0x7E00` 為基底計算，位址才會對。基底錯了 → `movw $msg_hello, %si` 載到錯位址 → 印亂碼。

> 注意：`.org 512`／`.org 1024` 是**段內相對偏移**（組譯時段從 0 起算），
> 連結後才整段平移到 0x7E00。所以 `.org 512` 對應的物理位址是 0x7E00+512 = 0x8000。

---

## 5. `Makefile` — 磁碟映像怎麼組成

```
boot.S   → boot.bin   (512 bytes，磁區 1)
stage2.S → stage2.bin (1024 bytes = 2 磁區，磁區 2~3)

os.img = cat boot.bin stage2.bin     ← 依磁區順序串接成一顆原始磁碟
```

- `boot.bin` 驗證必須剛好 **512 bytes**（MBR 規格）。
- `stage2.bin` 驗證必須是 **512 的非零倍數**，且要與 `boot.S` 的 `KERNEL_SECTORS` 一致
  （目前 stage2 用 `.org 1024` 補到 2 個磁區）。
- `cat` 串接後，`os.img` 的 byte 512~1535 正好是 stage2，對應磁區 2~3，
  與 Stage 1 「從磁區 2 讀 2 個磁區」完全吻合。

> ⚠️ **耦合點**：`boot.S` 的 `KERNEL_SECTORS` 必須 ≥ `stage2.bin` 的磁區數。
> Stage 2 變大時，兩邊要一起改（boot.S 調 `KERNEL_SECTORS`、stage2.S 調尾端 `.org`）。

---

## 6. 驗證

### 6-1 檢查產出物
```
build/boot.bin   = 512 bytes      (結尾 55aa = MBR 簽名)
build/stage2.bin = 1024 bytes     (offset 512 起就是第 2 磁區的字串)
build/os.img     = 1536 bytes
```

### 6-2 在 QEMU 執行（`make run`）
```
SeaBIOS (version ...)
Booting from Hard Disk...
Stage1: reading kernel from disk...
Stage1: read OK, jumping to stage2.
Stage2: running! loaded from disk via int 0x13.
Stage2: this text lives in the 2nd sector -> multi-sector read OK!
```
- 前兩行 Stage1 訊息 → bootloader 接管、開始讀磁碟。
- `read OK` 且沒有出現 `DISK READ ERROR!` → `int 0x13` 回傳 CF=0，讀取成功。
- 兩行 Stage2 訊息 → 成功跳進 0x7E00 執行。
- **第二行（住在第 2 磁區的字串）印出來 → 多磁區讀取確認無誤。** ✓

---

## 7. 常見錯誤總整理

| 錯誤 | 後果 | 正解 |
|------|------|------|
| 寫死磁碟號碼 `0x80` | 從軟碟/其他裝置開機時讀錯磁碟 | 用 BIOS 給的 `DL`，開頭就存進 `boot_drive` |
| 不檢查 Carry Flag、不重試 | 偶發讀取失敗就直接跑爛 | `jnc` 檢查 CF；失敗先 `AH=00h` 重置再重試 |
| 磁區號用 0 或從 1 開始算錯 | 讀到 bootloader 自己或讀失敗 | 磁區號 **1-based**，Stage 2 從磁區 **2** 起 |
| 把 kernel 載到 0x0000/0x0500 等 | 覆蓋 IVT / BDA / bootloader 自己 | 載到 `0x7E00`（緊接 bootloader 之後）|
| 一次讀取跨越 64KB 段邊界 | BIOS 讀取行為異常/出錯 | 控制單次讀取量；本例 1024B 不跨邊界 |
| `KERNEL_SECTORS` 比實際 kernel 小 | 只讀到一半，跳進去就崩 | 讓它涵蓋 stage2.bin 的完整磁區數 |
| stage2 連結位址不是 0x7E00 | 標籤位址全錯、印亂碼 | `stage2.ld` 設 `. = 0x7E00` |

---

## 8. 小結與下一步

這一步 bootloader 從「只會印字」進化成「能把磁碟上更大的程式載入並執行」，你理解了：
1. `int 0x13` 磁碟讀取（AH=02h）與失敗重試（AH=00h 重置 + 檢查 CF）
2. CHS 定址、磁區 1-based，以及為何讀第一條磁軌不受磁碟幾何影響
3. 用 BIOS 給的 `DL` 而非寫死磁碟號碼
4. 多階段（Stage 1 → Stage 2）的記憶體/磁碟佈局與 `ljmp` 交棒

**限制**：現在仍在 16-bit Real Mode，只能定址 1MB、沒有記憶體保護。
→ **Step 3** 要開啟 A20 線、建立 GDT，切換到 32-bit Protected Mode。
