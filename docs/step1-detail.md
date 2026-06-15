# Step 1 詳解 — 最小 Real Mode Bootloader

> 本文詳解 vibeOS 的第一個可執行成品：一個 512-byte 的 x86 real-mode bootloader，
> 開機後在螢幕印出 `Hello, OS!` 並停機。
> 對應檔案：`boot/boot.S`、`boot/boot.ld`、`Makefile`。

> **📌 注意**：本文記錄的是 **Step 1 完成時** 的狀態——`boot.S` 只印一行字就停機。
> `boot.S` 與 `Makefile` 會在下一步（Step 2 / PR #2）擴充為「用 `int 0x13` 從磁碟
> 載入 Stage 2」，屆時詳見 `docs/step2-detail.md`。本文的概念（開機鏈、Real Mode、
> 區段:偏移、MBR 簽名、建置流程）是後續所有步驟的基礎。

---

## 0. 什麼是 Bootloader？

電腦開機後，硬體無法直接「執行你的作業系統」——它只懂一套固定的開機流程。
**Bootloader** 就是這條流程的第一棒：一段被韌體載入並執行的小程式，負責把控制權一步步交給更大的系統。

它是整個 OS 的起點，所以要先理解開機這條鏈是怎麼接的。

---

## 1. 開機流程：從通電到我們的程式碼

```
通電
  │
  ▼
CPU 從 0xFFFF0 開始執行 BIOS（韌體）
  │
  ▼
BIOS 做 POST（硬體自我測試）
  │
  ▼
BIOS 讀磁碟第一個磁區（512 bytes）→ 載入到記憶體 0x7C00
  │
  ▼
檢查該磁區最後兩 byte 是否為 0x55 0xAA（開機簽名）
  │
  ├─ 不是 → 換下一個開機裝置 / 報錯
  │
  ▼ 是
BIOS 執行 jmp 0x7C00 → 控制權交給我們的 bootloader ★
```

**關鍵數字 `0x7C00`**：IBM PC 自 1981 年起的歷史慣例，BIOS 固定把開機磁區（MBR）載到這裡。
我們的程式碼必須假設自己在 `0x7C00` 執行，否則程式內所有標籤位址都會算錯。

---

## 2. Real Mode 是什麼？

CPU 開機後預設處於 **16-bit Real Mode**，特性：

| 特性 | 說明 |
|------|------|
| 定址上限 1MB | 早期只有 20 條位址線，2²⁰ = 1,048,576 bytes |
| 無記憶體保護 | 任何程式都能讀寫任意位址（方便但危險） |
| 可呼叫 BIOS 中斷 | 用 `int` 指令呼叫韌體服務（印字、讀磁碟…） |

### 「區段:偏移」定址
Real Mode 用兩個 16-bit 值合成實體位址：

```
實體位址 = 區段暫存器(segment) × 16 + 偏移(offset)
```

例如 `DS = 0x07C0`、偏移 `0x0000` → 實體 `0x07C0 × 16 = 0x7C00`。
我們的做法是把所有區段設為 0，偏移直接用 `0x7C00`，比較直觀。

> ⚠️ 這也是為什麼進來第一件事要初始化 `DS/ES/SS`：BIOS 跳進來時這些暫存器值不確定，不清零就可能算出錯誤位址。

---

## 3. AT&T 組譯語法速記（GAS）

本專案用 GNU Assembler 的 AT&T 語法：

| 規則 | 範例 |
|------|------|
| 暫存器加 `%` | `%ax`、`%si` |
| 立即數加 `$` | `$0x10`、`$0x7C00` |
| 順序是「來源, 目的」 | `movw %ax, %ds` 代表 `ds = ax`（與 Intel 相反） |

---

## 4. 逐段解析 `boot.S`

### 4-1 組譯指示
```asm
.code16          # 產生 16-bit 機器碼（Real Mode）
.org 0x0000      # 從 section 起點 offset 0 開始（搭配 linker 的 0x7C00）
.global _start   # 宣告進入點
```

### 4-2 初始化區段與堆疊
```asm
_start:
    cli                  # 關中斷，避免初始化堆疊時被打斷
    xorw  %ax, %ax       # ax = 0（xor 自己 = 清零，省 1 byte）
    movw  %ax, %ds       # DS = 0
    movw  %ax, %es       # ES = 0
    movw  %ax, %ss       # SS = 0
    movw  $0x7C00, %sp   # SP = 0x7C00，堆疊從這裡往「低位址」長
    sti                  # 重開中斷
```
- **為何先 `cli` 再設 `SS:SP`？** 設定堆疊的兩步（SS、SP）之間若被中斷打斷，中斷會用到半成品堆疊而崩潰。先關中斷可避免。
- **堆疊往下長**：`push` 時 SP 減 2，`pop` 時 SP 加 2。SP 設在 0x7C00，堆疊向下延伸不會踩到 bootloader 本身（它在 0x7C00 往上）。

### 4-3 印字主迴圈
```asm
    movw  $msg, %si      # SI = 字串起始位址

print_loop:
    lodsb                # AL = [DS:SI]，然後 SI++
    testb %al, %al       # AL == 0 ?（字串結尾的 null）
    jz    halt           # 是 → 結束
    movb  $0x0E, %ah     # BIOS 功能 0x0E：Teletype Output
    movw  $0x0007, %bx   # BH=0 頁碼，BL=0x07 白字黑底
    int   $0x10          # 呼叫 BIOS 螢幕服務，印出 AL
    jmp   print_loop     # 下一個字元
```

**BIOS `int 0x10` 印字參數：**
| 暫存器 | 值 | 意義 |
|--------|-----|------|
| AH | 0x0E | Teletype Output 功能 |
| AL | 字元 | 要印的 ASCII |
| BH | 0x00 | 顯示頁碼 |
| BL | 0x07 | 顏色（文字模式：白字黑底） |

`lodsb`（LOaD String Byte）一次讀一個 byte 到 AL 並自動 `SI++`，配合迴圈正好逐字印出。

### 4-4 停機
```asm
halt:
    cli                  # 關中斷
    hlt                  # CPU 停止，等待中斷（但已 cli，故永久停住）
    jmp halt             # 保底：某些環境 hlt 後仍可能繼續，無限迴圈攔住
```

### 4-5 資料與 MBR 簽名
```asm
msg:
    .asciz "Hello, OS!\r\n"          # 以 null(0x00) 結尾的字串；\r\n = 回車+換行

.fill 510 - (. - _start), 1, 0       # 用 0 填到第 510 byte
.word 0xAA55                         # offset 510~511：開機簽名（小端序存成 55 AA）
```
- `.` 是目前位址計數器，`(. - _start)` = 目前用掉的 byte 數。
- `510 - (. - _start)` 算出要補幾個 0，讓簽名剛好落在 offset 510–511。

---

## 5. `boot.ld` — Linker Script

組譯器只產生相對位址，linker script 負責告訴 linker「把程式放到哪個實體位址」。

```ld
SECTIONS {
    . = 0x7C00;                  /* 起始位址 = BIOS 載入 MBR 的位置 */
    .text : { *(.text) }         /* 機器碼（msg 字串其實也在這，見下方說明）*/
    .data : { *(.data) }         /* 有初值的全域變數（目前為空）*/
    .bss  : { *(.bss)  }         /* 未初始化的全域變數（目前為空）*/
}
```

> **⚠️ 注意：`msg` 其實落在 `.text`，不在 `.data`。**
> 因為 `boot.S` 全程沒有用 `.section .data` 指示切換 section，GAS 會把所有東西
> （含結尾的 `msg` 字串）都放進預設的 `.text`。可用 `readelf -S build/boot.elf` 驗證：
> 這顆 ELF 只有一個 `.text` section（512 bytes），`msg` 符號就位於其中（位址 `0x7C22`）。
> 上面 `.data`／`.bss` 兩條規則目前是空的，先保留作為模板——等 Step 4 接上 C kernel 後才會真正用到。

**為什麼一定要 0x7C00？** 程式內的 `msg`、`print_loop` 等標籤位址都是基於這個基底計算。
若連結位址錯了，`movw $msg, %si` 會載入錯誤位址，印出亂碼或跳錯地方。

### Real Mode 1MB 記憶體佈局參考
```
0x00000–0x003FF  中斷向量表 (IVT)        BIOS 建立
0x00400–0x004FF  BIOS 資料區 (BDA)
0x00500–0x07BFF  可用（堆疊向下長到這）
0x07C00–0x07DFF  ← Bootloader（512 bytes）
0x07E00–0x9FFFF  可用（之後載入 kernel）
0xA0000–0xFFFFF  硬體保留（顯卡、BIOS ROM）
```

---

## 6. `Makefile` — 建置流程

```
boot.S
  │ as --32              組譯
  ▼
boot.o（ELF，位址從 0 起）
  │ ld + boot.ld         連結並重定位到 0x7C00
  ▼
boot.elf（ELF，含 metadata）
  │ objcopy -O binary    只取純機器碼
  ▼
boot.bin（512 bytes 純二進位）→ 交給 QEMU
```

| 工具 | 旗標 | 作用 |
|------|------|------|
| `as` | `--32` | 產生 32-bit ELF 目的檔承載 16-bit 程式碼 |
| `ld` | `-m elf_i386 -T boot/boot.ld` | i386 格式 + 套用我們的 linker script |
| `objcopy` | `-O binary` | 去掉 ELF header，只留可開機的純機器碼 |

`make` 最後會驗證輸出**剛好 512 bytes**，否則報錯——這是 MBR 的硬性規格。

### 常用指令
```bash
make         # 建置，產生 build/boot.bin
make run     # 建置後用 QEMU 執行
make clean   # 清除 build/
```
> QEMU 用 `-nographic` 讓輸出直接進 terminal。離開：先按 `Ctrl-A`，再按 `X`。

---

## 7. 驗證

### 7-1 檢視產物（hex dump）
```
00000000: fa31 c08e d88e c08e d0bc 007c fbbe 227c
00000010: ac84 c074 09b4 0ebb 0700 cd10 ebf2 faf4
00000020: ebfc 4865 6c6c 6f2c 204f 5321 0d0a 0000
...
000001f0: 0000 0000 0000 0000 0000 0000 0000 55aa
```

把開頭機器碼對回組語，會發現完全吻合：

| bytes | 指令 |
|-------|------|
| `fa` | `cli` |
| `31 c0` | `xor %ax, %ax` |
| `8e d8` | `mov %ax, %ds` |
| `8e c0` | `mov %ax, %es` |
| `8e d0` | `mov %ax, %ss` |
| `bc 00 7c` | `mov $0x7c00, %sp` |
| `fb` | `sti` |
| `be 22 7c` | `mov $0x7c22, %si`（msg 在 0x7C22）|
| `ac` | `lodsb` |
| `84 c0` | `test %al, %al` |
| `74 09` | `jz halt` |
| `b4 0e` | `mov $0x0e, %ah` |
| `bb 07 00` | `mov $0x0007, %bx` |
| `cd 10` | `int $0x10` |
| `eb f2` | `jmp print_loop` |
| `fa f4` | `cli; hlt` |
| `eb fc` | `jmp halt` |
| `4865 6c6c 6f2c…0d0a 00` | `"Hello, OS!\r\n\0"` |
| 末尾 `55aa` | MBR 開機簽名 ✓ |

字串 `Hello`（`48 65 6c 6c 6f`）出現在 offset `0x22`，正好對應 `mov $0x7c22, %si`。

### 7-2 在 QEMU 執行
```
SeaBIOS (version ...)
Booting from Hard Disk...
Hello, OS!
```
✓ 成功印出，bootloader 接管後印字並停機。

---

## 8. 常見錯誤總整理

| 錯誤 | 後果 | 正解 |
|------|------|------|
| 沒初始化 `DS/ES/SS` 就讀資料 | 算出錯誤實體位址、印出亂碼 | 進來先把區段暫存器清零 |
| 設 `SS:SP` 中間沒關中斷 | 中斷用到半成品堆疊而崩潰 | 先 `cli`，設完再 `sti` |
| 忘記填到 510 bytes | 簽名位置錯，BIOS 不認、不開機 | `.fill 510 - (. - _start), 1, 0` |
| 漏掉 `0xAA55` 簽名 | BIOS 跳過此裝置 | 最後 `.word 0xAA55` |
| linker 位址不是 0x7C00 | 標籤位址全錯，跳錯/亂碼 | linker script `. = 0x7C00` |
| 用 `ret` 想結束 | real mode 無處可返回，行為未定義 | 用 `cli; hlt` 停機 |
| 輸出不是 512 bytes | 不符 MBR 規格 | Makefile 已自動檢查大小 |

---

## 9. 小結與下一步

這一步你得到一個**真正能開機**的 512-byte 程式，並理解了：
1. 開機鏈：通電 → BIOS → `0x7C00` → 我們的程式碼
2. Real Mode 的區段:偏移定址與 BIOS 中斷
3. MBR 結構（512 bytes + `0xAA55` 簽名）與完整建置流程

**限制**：512 bytes 太小，塞不下真正的 kernel。
→ **Step 2** 要讓 bootloader 學會用 `int 0x13` 從磁碟讀取更多磁區，把較大的 kernel 載入記憶體。
