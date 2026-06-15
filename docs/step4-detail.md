# Step 4 詳解 — 設好 stack，跳進 C kernel

> 本文詳解 vibeOS 的第四個里程碑：在 Protected Mode 之上建立一個 **freestanding C 環境**，
> 把控制權從手寫組語交給用 C 寫的 `kernel_main()`。從這一步開始，kernel 主要用 C 來寫。
> 對應檔案：`kernel/kernel.c`（新增）、`boot/stage2.S`、`boot/stage2.ld`、`boot/boot.S`、`Makefile`。

---

## 0. 為什麼需要這一步？

Step 3 結束時我們在 32-bit Protected Mode，但還是**手寫組語**。組語適合做硬體切換這種底層動作，
但要寫一個有結構的作業系統（驅動、資料結構、邏輯），用 C 會輕鬆太多。

問題是：C 程式平常跑在「hosted 環境」——背後有作業系統、有 libc、有 crt0 啟動碼幫忙鋪好一切。
我們的 kernel 底下**什麼都沒有**，所以必須自己把 C 需要的最小環境鋪好，才能安全地呼叫第一個 C 函式。

---

## 1. 三大核心觀念

### ① freestanding 環境（無 libc、無 crt0，需自備一切）
- **freestanding** = 不假設有作業系統/標準函式庫。用 `-ffreestanding` 編譯。
- 不能 `#include <stdio.h>`，連 `uint8_t` 都要自己 `typedef`。
- 進入點不是 `main()`，而是我們自己約定、由組語呼叫的 `kernel_main()`。
- 沒有 crt0 幫忙，所以 **`.bss` 要自己清零、堆疊要自己設**。

### ② linker script 把 kernel 放到固定位址
- 組語器只產生相對位址；linker script 決定「程式放到哪個位址、各 section 怎麼排」。
- 本步把 `stage2.o`（trampoline）+ `kernel.o`（C）用 **同一個 linker script** 連結成一塊：
  stage2 的進入點排在最前面（`0x7E00`），C kernel 緊接在後。
- 好處：Stage 1 一次就把整塊載入，**不必分開載入、也不必手動算 kernel 的位址**——
  `call kernel_main` 的位址交給 linker 解析。

> 💡 **為什麼放在 0x7E00 附近，而不是課本常見的 0x100000（1MB）？**
> 載入到 1MB 以上需要額外機制（real mode 的 `int 0x13` 緩衝區是 20-bit，搆不到 1MB 以上，
> 得先載到低位再搬上去）。那是「磁碟載入」的議題，會模糊掉本步的重點（C 環境）。
> 所以這裡先把 kernel 接在 Stage 2 之後一起載入；等之後基礎設施更完整再搬到高位也不遲。

### ③ 組語與 C 的呼叫慣例（cdecl）
- i386 的 C 用 **cdecl**：參數由右往左 push 到堆疊、呼叫端負責清理、返回值放 `eax`。
- 我們的 `kernel_main(void)` 沒有參數，所以組語端只要把堆疊設好，`call kernel_main` 即可。
- 呼叫前 CPU 狀態要正確：**段暫存器、堆疊指標 `esp`、方向旗標 `DF=0`** 都要就緒。

---

## 2. freestanding 的 `kernel.c`

```c
typedef unsigned char  uint8_t;
typedef unsigned short uint16_t;

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

void kernel_main(void) {
    const char *msg = "[C] kernel_main running -- we are in C now!";
    volatile uint16_t *vga = (volatile uint16_t *)0xB8000 + 80;  /* 第 2 列 */
    for (int i = 0; msg[i]; i++) {
        vga[i] = ((uint16_t)0x0F << 8) | (uint8_t)msg[i];   /* VGA：屬性<<8 | 字元 */
        outb(0x3F8, (uint8_t)msg[i]);                       /* 序列埠 */
    }
}
```
- **沒有任何標準標頭**，型別自己定義。
- I/O 指令 C 沒有，用 inline 組語 `outb`（`"a"`=AL、`"Nd"`=DX/立即數）。
- VGA 用 `volatile uint16_t *` 直接寫記憶體映射的文字緩衝區（`volatile` 防止編譯器把寫入最佳化掉）。

---

## 3. 把 trampoline + kernel 連結成一塊（`stage2.ld`）

```ld
ENTRY(_stage2)
SECTIONS {
    . = 0x7E00;
    .text : {
        *(.text.boot)       /* stage2 進入點，必須在最前面 → 落在 0x7E00 */
        *(.text)            /* 其餘程式碼，含 C kernel */
    }
    .rodata : { *(.rodata) *(.rodata.*) }
    .data   : { *(.data) }
    .bss : {
        __bss_start = .;
        *(.bss) *(COMMON)
        __bss_end = .;
    }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame) }
}
```

兩個關鍵設計：

1. **`.text.boot` 排最前面**：Stage 1 是 `ljmp` 到「0x7E00 這個位址」，所以 0x7E00 的第一個 byte
   一定要是 `_stage2`。`stage2.S` 把進入點放進 `.text.boot` 這個專屬 section，linker script 再把它
   列在 `.text` 之前，就能保證它落在 0x7E00。（可用 `i686-elf-nm -n` 確認 `_stage2` 是位址最小的符號。）

2. **匯出 `__bss_start` / `__bss_end`**：讓組語知道 `.bss` 的範圍，才能把它清零。

> `/DISCARD/` 把編譯器附帶、開機用不到的 section（`.eh_frame`、`.comment`…）丟掉，
> 讓 `objcopy -O binary` 出來的純二進位乾淨。

---

## 4. trampoline 的三件準備事（`stage2.S`）

切到 32-bit 之後（Step 3 已完成段暫存器重設），多做三件事把棒子交給 C：

```asm
    movl  $0x90000, %esp        # ① 設 32-bit 堆疊

    # ...（寫 [PM] 到 VGA + 序列埠，證明 protected mode）...

    cld                         # ② 清 .bss：rep stosb 需要 DF=0
    movl  $__bss_start, %edi
    movl  $__bss_end, %ecx
    subl  %edi, %ecx            #   ecx = bss byte 數
    xorl  %eax, %eax
    rep   stosb                 #   把 [edi..edi+ecx) 全寫 0

    call  kernel_main           # ③ cdecl 呼叫 C（無參數，直接 call）

    cli                         # kernel_main 返回的話就停機（這一步它不會返回）
3:  hlt
    jmp   3b
```

> ⚠️ **不清 .bss 的後果**：C 標準保證未初始化的全域變數一開始是 0。hosted 環境由 crt0 負責，
> 但裸機沒人做。若不清，那塊記憶體會是開機時的殘值，全域變數的「初值」變成垃圾 → 詭異的 bug。
> （本步的 `kernel.c` 剛好沒有全域變數，bss 長度為 0，但清零程式碼先就位，之後就不必再補。）

---

## 5. 建置流程的改變（`Makefile`）

| 改變 | 內容 |
|------|------|
| 改用 cross-compiler | `as`→`i686-elf-as`、`ld`→`i686-elf-ld`、新增 `i686-elf-gcc`（不再用系統工具）|
| 編譯 C | `i686-elf-gcc -ffreestanding -O2 -Wall -Wextra -c` |
| 連結兩個 .o | `stage2.o` + `kernel.o` 一起餵給 `ld -T stage2.ld` |
| 補零到固定磁區 | `objcopy` 後用 `truncate` 把 `stage2.bin` 補到 `STAGE2_SECTORS`(=8) 個磁區 |

> ⚠️ **耦合點**：Makefile 的 `STAGE2_SECTORS` 必須與 `boot/boot.S` 的 `KERNEL_SECTORS` 一致
> （都設 8）。stage2 映像被補零到 8 磁區、boot.S 也讀 8 磁區。kernel 變大超過 4KB 時兩邊一起調大。
> 選 8 磁區（讀磁區 2~9）還有個好處：仍在磁碟第一條磁軌內，避開 CHS 跨磁軌的幾何問題。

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
[C] kernel_main running -- we are in C now!
```
- `[PM]` 由組語寫出（Step 3）。
- **`[C]` 由 C 函式 `kernel_main` 寫出 → 組語成功把控制權交給 C，freestanding 環境建立完成。** ✓

---

## 7. 常見錯誤總整理

| 錯誤 | 後果 | 正解 |
|------|------|------|
| 沒加 `-ffreestanding` | gcc 假設有 hosted 環境、可能引入 libc 假設 | CFLAGS 加 `-ffreestanding` |
| 用系統 `gcc` 編 kernel | 連到 host libc，裸機上爆 | 用 Step 0 的 `i686-elf-gcc` |
| 呼叫 C 前沒設好 `esp` | push/call 寫到亂七八糟的位址 | 進 32-bit 先 `movl $0x90000, %esp` |
| 假設 `.bss` 已清零 | 全域變數初值是垃圾 | 組語用 `__bss_start/end` 自己 `rep stosb` 清 |
| `rep stosb` 前沒 `cld` | DF=1 時往回寫，清錯範圍 | 清 bss 前先 `cld` |
| 進入點沒排在 0x7E00 | Stage 1 ljmp 跳到的不是 `_stage2` | 用 `.text.boot` + linker script 排最前面 |
| `STAGE2_SECTORS` 與 `KERNEL_SECTORS` 不一致 | 只載入一半 kernel，跳進去就崩 | 兩邊同步；Makefile 超大小時會報錯提醒 |

---

## 8. 小結與下一步

這一步從「手寫 32-bit 組語」進化到「能跑 C」，你理解了：
1. freestanding 環境（無 libc/crt0，型別自定義、`kernel_main` 取代 `main`、自己清 bss）
2. 用 linker script 把 trampoline + C kernel 連結成一塊、控制 section 排列與進入點位址
3. 組語與 C 的 cdecl 銜接（設 esp、清 bss、`call`）

**限制**：現在印字是「直接硬寫 VGA 記憶體 + 序列埠」，沒有座標、不會捲動、沒有游標。
→ **Step 5** 要寫一個正式的 VGA 文字模式驅動（`putchar`、座標、捲動、硬體游標），讓 kernel 有真正的螢幕輸出能力。
