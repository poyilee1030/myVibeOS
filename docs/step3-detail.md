# Step 3 詳解 — 開 A20、建立 GDT、切換到 Protected Mode

> 本文詳解 vibeOS 的第三個里程碑：把 CPU 從 16-bit Real Mode 切換到
> **32-bit Protected Mode**。這是日後能跑 C kernel、能定址 1MB 以上記憶體的前提。
> 對應檔案：`boot/stage2.S`（本步整個改寫）。

---

## 0. 為什麼需要這一步？

Step 2 結束時，我們還困在 16-bit Real Mode，它有三個硬限制：

| 限制 | 後果 |
|------|------|
| 只能定址 1MB | 塞不下真正的 kernel / 大量資料 |
| 沒有記憶體保護 | 任何程式都能踩任何位址，無法做使用者/核心隔離 |
| 區段定址笨重 | 「段×16+偏移」，每段最大 64KB |

**Protected Mode** 解決了這些問題：32-bit 定址（4GB）、有特權等級與記憶體保護、可搭配分頁。
切換過去需要三件事，缺一不可——這就是本步的「三大核心觀念」。

---

## 1. 三大核心觀念

### ① GDT — 全域描述符表（Global Descriptor Table）

Real Mode 用「段暫存器 × 16」算位址；Protected Mode 改用 **描述符（descriptor）**：
段暫存器裡放的不再是數值，而是一個 **選擇子（selector）**，指向 GDT 裡的某個描述符，
描述符再定義那段區段的 **base（基底）/ limit（長度）/ 權限**。

我們建立最單純的 **flat model**：三個描述符

| 選擇子 | 用途 | base | limit | 說明 |
|:---:|------|:---:|:---:|------|
| `0x00` | null | — | — | 第一個依規定必須全 0 |
| `0x08` | code | 0 | 4GB | 程式碼，可執行/可讀 |
| `0x10` | data | 0 | 4GB | 資料，可讀寫 |

base=0、limit=4GB 等於「讓區段化形同虛設」，之後可以把整個 4GB 當成一塊連續空間直接定址。

### ② A20 line — 第 21 條位址線

早期 8086 只有 20 條位址線（A0–A19），存取超過 1MB 會「繞回」(wrap around) 到低位址。
後來為了相容，第 21 條線（**A20**）預設被「關住」。
要在 Protected Mode 定址 1MB 以上，**必須先打開 A20**，否則高位址會詭異地繞回。

### ③ 設 CR0.PE 後必須 far jump

切換動作本身只有一行：把 `CR0` 的 **PE 位元（bit 0）** 設為 1。
但這一刻 CPU 雖然進了 Protected Mode，**`CS` 仍是舊的 16-bit 值**。
必須緊接著做一次 **far jump**，它會：
1. 清空 CPU 的指令 pipeline（裡面可能還有用舊模式解碼到一半的指令）
2. 把 `CS` 載成新的 32-bit 程式碼選擇子
3. 跳進 32-bit 程式碼

少了這個 far jump，就還在用舊的 16-bit `CS` 執行 → 行為錯亂。

---

## 2. A20 詳解：三種開法

| 方法 | I/O | 優缺點 |
|------|-----|--------|
| 鍵盤控制器 | port `0x64`/`0x60` | 最古老、步驟最囉嗦（要等控制器 ready） |
| **Fast A20 Gate** | port `0x92` | 最簡單，QEMU 支援 ← 本檔採用 |
| BIOS 服務 | `int 0x15, AX=2401` | 交給 BIOS，但不保證每台都有 |

本檔的 `enable_a20` 用 Fast A20：

```asm
inb     $0x92, %al
testb   $0x02, %al      # bit1 已是 1 → A20 早就開了
jnz     1f
orb     $0x02, %al      # 設 bit1=1：開啟 A20
andb    $0xFE, %al      # ★清 bit0=0：避免不小心觸發 port 0x92 的「fast reset」
outb    %al, $0x92
1:
```

> ⚠️ **port 0x92 的 bit0 是「fast system reset」**。如果寫值時不小心把 bit0 設成 1，
> 機器會立刻重開機。所以一定要 `and $0xFE` 把它清掉。

---

## 3. GDT 描述符的 bit 佈局

每個描述符 8 bytes，欄位被拆得很零碎（為了相容 80286 的歷史包袱）：

```
 byte:  0     1     2     3      4      5      6     7
       └limit└limit└base └base  └base  access flags└base
        15:0       15:0  23:16         +limit      31:24
                                        19:16
```

以本檔的 **code 描述符** 為例：

```asm
.word 0xFFFF   # limit[15:0]  = 0xFFFF
.word 0x0000   # base[15:0]   = 0
.byte 0x00     # base[23:16]  = 0
.byte 0x9A     # access byte
.byte 0xCF     # flags(高4位) + limit[19:16](低4位)
.byte 0x00     # base[31:24]  = 0
```

**access byte `0x9A` = `1001 1010`：**

| bit | 值 | 意義 |
|:---:|:---:|------|
| 7 (P) | 1 | Present，描述符有效 |
| 6-5 (DPL) | 00 | 特權等級 0（kernel） |
| 4 (S) | 1 | 一般區段（非系統段） |
| 3-0 (type) | 1010 | 可執行 + 可讀的程式碼段 |

data 描述符的 access 是 `0x92 = 1001 0010`，type=`0010`＝可讀寫的資料段。

**flags+limit `0xCF` = `1100 1111`：**

| bit | 值 | 意義 |
|:---:|:---:|------|
| 7 (G) | 1 | Granularity=4KB：limit 以 4KB 為單位 → 0xFFFFF×4KB = **4GB** |
| 6 (D/B) | 1 | 預設運算/位址大小 = **32-bit** |
| 5 (L) | 0 | 非 64-bit 模式 |
| 4 (AVL) | 0 | 保留 |
| 3-0 | 1111 | limit[19:16] |

最後 `lgdt` 載入的是一個 6-byte 結構：**limit(2 bytes) + base(4 bytes)**：

```asm
gdt_descriptor:
    .word gdt_end - gdt_start - 1   # limit = 表總大小 - 1
    .long gdt_start                 # base  = GDT 的線性位址
```

> 💡 **為什麼 `.long gdt_start` 直接就是對的線性位址？**
> 因為 `stage2.ld` 把整個 stage2 連結在 `0x7E00`，所以 `gdt_start` 這個符號的值
> 已經是「0x7E00 + 段內偏移」的絕對位址。又因為我們的 base 都是 0（flat / identity），
> 線性位址 = 實體位址，剛好吻合 Stage 1 把我們載入的位置。
>
> （補充：在 real mode 執行 `lgdt` 時只會載入 24-bit 的 base，但我們的 GDT 在 0x7Exx，
> 遠小於 2²⁴，所以完全沒問題。）

---

## 4. 逐段解析 `stage2.S`

### 4-1 切換流程（16-bit 段）
```asm
_stage2:
    movw  $msg_rm, %si
    call  rm_print          # 最後一則 real-mode 訊息（之後就不能用 int 0x10 了）
    call  enable_a20        # ① 開 A20
    cli                     # 關中斷：還沒有 IDT，來中斷會直接當機
    lgdt  gdt_descriptor    # ② 載入 GDT
    movl  %cr0, %eax
    orl   $0x1, %eax        # ③ 設 PE 位元
    movl  %eax, %cr0
    ljmp  $CODE_SEL, $protected_mode_entry   # far jump：換 CS、清 pipeline、進 32-bit
```

### 4-2 進入 32-bit（`.code32` 段）
```asm
.code32
protected_mode_entry:
    movw  $DATA_SEL, %ax    # far jump 只換了 CS，其餘段暫存器要全部重設
    movw  %ax, %ds
    movw  %ax, %es
    movw  %ax, %fs
    movw  %ax, %gs
    movw  %ax, %ss
    movl  $0x90000, %esp    # 設 32-bit 堆疊
```
> ⚠️ **far jump 只重設了 `CS`**。`ds/es/fs/gs/ss` 還是 real-mode 的舊值，若不重設，
> 接下來任何記憶體存取或 `push` 都會用到錯誤的段 → 立刻爆。這是最常見的踩雷點。

### 4-3 證明存活：寫 VGA + 序列埠
```asm
    movl  $msg_pm, %esi
    movl  $0xB8000, %edi    # VGA 文字緩衝區
1:
    movb  (%esi), %al
    testb %al, %al
    jz    2f
    movb  %al, (%edi)       # VGA：偶數 byte = 字元
    movb  $0x0F, 1(%edi)    # VGA：奇數 byte = 屬性（亮白字黑底）
    addl  $2, %edi
    movw  $0x3F8, %dx       # COM1
    outb  %al, %dx          # 序列埠：同一個字元（給無圖形介面驗證）
    incl  %esi
    jmp   1b
2:
    hlt                     # 停在這；Step 4 會從這裡接到 C kernel
    jmp   2b
```

---

## 5. 怎麼證明切換成功？

進 32-bit 後 BIOS `int 0x10` 不能用了，所以用兩條路輸出同一行字：

| 輸出 | 位址 | 在哪看得到 | 用途 |
|------|------|-----------|------|
| VGA 文字緩衝區 | `0xB8000` | 有螢幕的 QEMU 視窗 | 視覺證明，也預習 Step 5 |
| 序列埠 COM1 | port `0x3F8` | `-nographic` 的 terminal / log | **無圖形介面也能擷取** |

只要看到 `[PM] 32-bit protected mode active!`，就代表 far jump 之後的 32-bit 程式碼真的執行了
（這行是用 32-bit 指令 `outb` 一個一個字元寫出去的）。

> 💡 想在「圖形視窗」裡親眼看到 VGA 那行字，可以改用有顯示的方式跑 QEMU（拿掉 `-nographic`）。
> 在無顯示的環境裡，序列埠那條路就是我們的驗證依據。

---

## 6. 驗證（QEMU headless）

```bash
make
timeout 8 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic -serial mon:stdio
```

輸出：
```
Stage1: reading kernel from disk...
Stage1: read OK, jumping to stage2.
Stage2 (real mode): enabling A20, loading GDT, entering protected mode...
[PM] 32-bit protected mode active!
```
- 前三行：real mode 一路到「準備切換」。
- **`[PM]` 那行由 32-bit 程式碼寫出 → Protected Mode 切換確認成功。** ✓

---

## 7. 常見錯誤總整理

| 錯誤 | 後果 | 正解 |
|------|------|------|
| 設 PE 後忘了 far jump | 還在跑舊的 16-bit CS，行為錯亂 | `ljmp $CODE_SEL, $entry` |
| 切換後沒重設 `ds/es/ss/fs/gs` | 用到舊段值，記憶體存取/堆疊爆掉 | 進 32-bit 馬上把它們設成 DATA_SEL |
| GDT 描述符 base/limit/granularity/32-bit 位元擺錯 | 區段大小或模式不對，跳進去就爆 | 對照第 3 節 bit 表逐欄檢查 |
| `lgdt` 給錯線性位址 | CPU 讀到垃圾描述符 | 確認 stage2 連結在 0x7E00、base 用絕對符號 |
| 沒開 A20 | 1MB 以上位址繞回，高位資料讀寫錯亂 | 進 PM 前先 `enable_a20` |
| 開 A20 時 port 0x92 的 bit0 沒清 | 觸發 fast reset，機器立刻重開 | `and $0xFE` 清掉 bit0 |
| 切換期間沒 `cli` | 還沒 IDT 就來中斷 → 直接當機 | `cli`，等 Step 6 建好 IDT 再開 |
| 第一個描述符不是 null | CPU 規定違反，載入失敗 | GDT[0] 必須全 0 |

---

## 8. 小結與下一步

這一步 CPU 正式從 16-bit Real Mode 進化到 32-bit Protected Mode，你理解了：
1. GDT 與 flat model（null/code/data 三個描述符、選擇子、描述符 bit 佈局）
2. A20 line 的由來與 Fast A20 開法（以及 bit0 fast-reset 陷阱）
3. 設 `CR0.PE` 後為何**必須** far jump，以及切換後要重設所有段暫存器

**限制**：現在是「手寫 32-bit 組語」，還沒有 C 環境。
→ **Step 4** 要設好 stack、寫 linker script，把控制權交給用 C 寫的 kernel。
