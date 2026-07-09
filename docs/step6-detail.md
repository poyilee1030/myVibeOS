# Step 6 詳解 — IDT 與中斷處理框架

> 本文詳解 vibeOS 的第六個里程碑：建立 **IDT(Interrupt Descriptor Table)與 ISR 中斷處理框架**，
> 讓 CPU 遇到例外（除以零、無效指令、page fault…）時不再直接三重錯誤重開機，
> 而是跳進我們寫的處理函式——這是日後接上鍵盤（硬體中斷）的地基。
> 對應檔案：`kernel/idt.h`、`kernel/idt.c`、`kernel/isr.h`、`kernel/isr.c`、
> `kernel/isr_stubs.S`（以上皆新增）、`kernel/kernel.c`、`Makefile`、`boot/boot.S`。

---

## 0. 為什麼需要這一步？

到 Step 5 為止，kernel 只會「單向輸出」。要做互動式終端機，得能對「事件」做反應——
鍵盤按鍵就是一種**硬體中斷**。但在接鍵盤之前，CPU 要求你先把「中斷來了要跳去哪」
的那張表(IDT)建好；而且一旦程式出錯（除以零、跳到垃圾位址），CPU 也是走同一套機制
發出**例外**。沒有 IDT 的話，任何例外都會演變成 triple fault → 機器直接重開。
所以這一步就是：**把 256 格的 IDT 建起來、鋪好 0~31 號 CPU 例外的處理框架**。

---

## 1. 三大核心觀念

### ① IDT——256 格的「中斷跳轉表」
Protected mode 下，CPU 收到「第 n 號中斷/例外」時，到 IDT 第 n 格(8-byte 的
**gate descriptor**)查出：處理函式位址(offset)、用哪個 code segment 跑(selector)、
權限與門的種類(type_attr)。表在哪裡則由 `lidt` 指令載入的 6-byte 描述(limit+base)
告訴 CPU——跟 Step 3 的 `lgdt` 是同一個套路。

### ② 例外(exception)vs 硬體中斷(IRQ)；trap vs fault
- **例外**：CPU 執行指令時自己發現問題，**同步**發生（除以零、無效指令、#GP、#PF）。
  固定佔用向量 **0~31**，這是 Intel 規定死的。
- **硬體中斷**：周邊裝置（PIT、鍵盤…）透過 PIC **非同步**送進來，向量可以重新映射
  （Step 7 會把它們搬到 32~47）。
- 例外又分兩種，決定「處理完能不能繼續跑」：
  - **trap**（3 號中斷點、4 號溢位）：CPU 推上堆疊的 `eip` 指向**下一條指令**，
    處理完 `iret` 回去就繼續跑，像沒事發生一樣。
  - **fault**（0 號除零、13 號 #GP、14 號 #PF…）：`eip` 指向**出事的那條指令本身**，
    直接返回會再執行一次、再炸一次、無限輪迴。正經 OS 會先修好原因(如 #PF 把頁
    調進來)再返回；我們現在沒東西可修，所以印出暫存器現場後停機（教學版 panic）。

### ③ ISR stub 必須用組語：保存暫存器 + 統一堆疊 + `iret`
C 函式當不了中斷處理入口，有三個硬理由：
1. 中斷返回必須用 **`iret`**（一次彈回 eip/cs/eflags）；C 的 `ret` 只彈 eip，堆疊立刻歪掉。
2. 中斷可能在**任何一條指令之間**發生，**所有**暫存器都要原封不動保存/還原；
   C 只保證保住 callee-saved 那幾個。
3. 有些例外 CPU 會**多推一個 error code**（8、10、11、12、13、14、17 號），其他不會。
   堆疊長相不一致，C 端沒辦法用同一個結構讀。stub 的招數：沒有 error code 的**補推一個 0**，
   兩種框架從此長一樣。

---

## 2. gate descriptor 的 8 bytes(idt.c)

```
bytes 0-1   offset[15:0]     處理函式位址低 16 bits
bytes 2-3   selector         code segment 選擇子(我們的 0x08)
byte  4     zero             保留,必須為 0
byte  5     type_attr        P(1) DPL(2) S(1) type(4)
bytes 6-7   offset[31:16]    處理函式位址高 16 bits
```

`type_attr = 0x8E = 1000_1110b`：P=1（有效）、DPL=00（只許 ring0）、S=0（系統描述符）、
type=1110（**32-bit interrupt gate**，進門時 CPU 自動清 IF，避免處理到一半又被中斷）。

C 這邊用 `__attribute__((packed))` 禁止編譯器塞 padding——這是「照硬體規格擺 bytes」
的結構，一個 byte 都不能歪：

```c
struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  zero;
    uint8_t  type_attr;
    uint16_t offset_high;
} __attribute__((packed));
```

載入跟 GDT 一模一樣的配方：`limit = sizeof(idt) - 1`（**要減 1**）、base 給線性位址，
然後 `lidt`：

```c
idtp.limit = sizeof(idt) - 1;
idtp.base  = (uint32_t)&idt;
__asm__ volatile ("lidt %0" : : "m"(idtp));
```

> 💡 `lidt` 只是把「表在哪」記進 IDTR；CPU 每次接到中斷都**即時查記憶體**，
> 所以先 `lidt` 後填格子完全沒問題。清成 0 的格子 P=0（不存在），誤觸會變成
> 一個「查得到的例外」而不是亂跳。

---

## 3. 逐段解析 `isr_stubs.S`

**兩個巨集，產生 32 個長得幾乎一樣的 stub：**

```asm
.macro ISR_NOERR n
    .global isr\n
isr\n:
    pushl   $0              /* 補假 error code,統一堆疊框架 */
    pushl   $\n             /* 向量編號 */
    jmp     isr_common
.endm

.macro ISR_ERR n
    .global isr\n
isr\n:                      /* CPU 已經推了 error code */
    pushl   $\n
    jmp     isr_common
.endm
```

哪些例外有 error code 是手冊規定死的，展開時照表宣告：

```asm
ISR_NOERR  0    /* #DE 除以零 */
...
ISR_ERR    8    /* #DF double fault */
ISR_ERR   10    /* #TS */  ISR_ERR 11 /* #NP */  ISR_ERR 12 /* #SS */
ISR_ERR   13    /* #GP */  ISR_ERR 14 /* #PF */
ISR_ERR   17    /* #AC */
...其餘皆 ISR_NOERR
```

**共同出口 `isr_common`——存、切段、呼叫 C、還原、`iret`：**

```asm
isr_common:
    pusha                   /* 8 個通用暫存器 */
    push  %ds
    push  %es
    push  %fs
    push  %gs
    movw  $DATA_SEL, %ax    /* 切到 kernel 資料段(0x10) */
    movw  %ax, %ds
    ...
    cld                     /* SysV ABI:進 C 前 DF 必須為 0(原值在 eflags,iret 會還原) */
    movl  %esp, %eax        /* esp 此刻指向框架最低處 = struct regs* */
    pushl %eax
    call  isr_handler       /* → C */
    addl  $4, %esp
    pop   %gs ... pop %ds
    popa
    addl  $8, %esp          /* 丟掉 int_no + err_code */
    iret                    /* 不是 ret! */
```

進 `isr_common` 後堆疊（高位址 → 低位址）長這樣，跟 `isr.h` 的 `struct regs`
**欄位順序一一對應**（由低往高 = 由「最後 push」往「最先 push」）：

```
eflags ← cs ← eip            CPU 自動推(ring0 內不推 useresp/ss)
err_code ← int_no            CPU 推或 stub 補 0;stub 推編號
eax ecx edx ebx esp ebp esi edi     pusha
ds es fs gs                          逐一 push
↑ esp = struct regs 的起點,直接當參數丟給 C
```

最後用 `.irp` 產生一張 32 格的位址表，C 端迴圈讀表填 IDT，免寫 32 行 extern：

```asm
.global isr_stub_table
isr_stub_table:
.irp n, 0,1,2,...,31
    .long isr\n
.endr
```

---

## 4. C 端(isr.c)：trap 返回、fault 停機

```c
void isr_handler(struct regs *r) {
    /* 印 "EXC n: 名字  err=...  eip=..." */
    if (r->int_no == 3 || r->int_no == 4) return;   /* trap:繼續跑 */
    /* fault:dump 全部暫存器 → "System halted." → cli; hlt 迴圈 */
}
```

安裝就是把表抄進 IDT：

```c
extern uint32_t isr_stub_table[32];
void isr_install(void) {
    for (int i = 0; i < 32; i++)
        idt_set_gate(i, isr_stub_table[i]);
}
```

> ⚠️ 注意此時**還沒開中斷**(`sti` 是 Step 7 remap PIC 之後的事)。例外不受 IF 影響、
> 隨時會觸發，所以光有例外框架就能完整測試；硬體中斷則要等 PIC remap 才能安全地開。

---

## 5. Makefile 與 boot.S 的配套修改

- kernel 第一次出現**組語檔**(`isr_stubs.S`)，新增一條 pattern rule。用 `$(CC)` 而不是
  `$(AS)`：大寫 `.S` 慣例上代表「要先過 C preprocessor」，gcc 會自動先 cpp 再組譯，
  將來 `.S` 才能 `#include` 共用常數：

```makefile
build/%.o: kernel/%.S
	@mkdir -p build
	$(CC) $(CFLAGS) -c -o $@ $<
```

- IDT 表(256×8=2KB)放 `.bss`，不佔映像大小（由 stage2 開機清零）；但 stub+處理碼
  讓 stage2 映像從 1828 → **4481 bytes，超過了 8 磁區(4096)的上限**。
  把 `Makefile` 的 `STAGE2_SECTORS` 與 `boot/boot.S` 的 `KERNEL_SECTORS` **一起**調成 16
  （兩者必須一致，Makefile 的檢查會擋下超標；16 磁區從磁區 2 讀到 17，仍在第一條磁軌內）。

---

## 6. 驗證

kernel_main 做兩個實驗，正好對應 trap 與 fault：

```bash
timeout 10 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic \
  -serial mon:stdio > /tmp/boot.log 2>&1; cat /tmp/boot.log
```

實測輸出（節錄）：

```
vibeOS -- IDT & ISR framework (Step 6)
=======================================
idt: 256 gates cleared, lidt loaded.
isr: exception handlers 0..31 installed.

[test 1] trigger breakpoint: int $3 (a trap; expect to come back)
EXC 0x00000003: Breakpoint (#BP)  err=0x00000000  eip=0x00007F94
[test 1] back from ISR via iret -- kernel is still alive!

[test 2] trigger divide-by-zero (a fault; handler will halt)
EXC 0x00000000: Divide Error (#DE)  err=0x00000000  eip=0x00007FCB
  eax=0x00000001  ebx=0x00007E00  ecx=0x00000000  edx=0x00000000
  esi=0x00007F1E  edi=0x000097E0  ebp=0x0008FFF8  esp=0x0008FFE0
  cs =0x00000008  eflags=0x00000046
Unrecoverable fault. System halted.
```

三個驗證點：
- **test 1 回得來**：`int $3` 進 ISR、印出 EXC 3、`iret` 返回後下一行照印 → 存/還原
  暫存器與 `iret` 全對。
- **test 2 停在 handler**：除零後印出現場、`NOT REACHED` **沒有**出現 → fault 的
  「不能返回」處理正確。
- **dump 的值對得上**：`eax=1、ecx=0、edx=0` 正是我們塞的除法運算元；`cs=0x08` 是
  GDT code 段；`esp=0x8FFE0` 在 stage2 設的 0x90000 堆疊下方、且低於 `ebp=0x8FFF8`
  （dump 印的是「被中斷程式當下」的 esp：`pusha` 存的值指向例外框架本身，
  isr.c 會加回 int_no/err_code/eip/cs/eflags 共 20 bytes 再印）。

---

## 7. 常見錯誤總整理

| 錯誤 | 後果 | 正解 |
|------|------|------|
| 用 `ret` 而非 `iret` 返回 | 堆疊歪掉，跳到垃圾位址 | 中斷返回只能 `iret`（彈 eip/cs/eflags）|
| 沒處理 error code 的差異 | 有 err code 的例外堆疊錯位，`struct regs` 全讀歪 | 無 err code 的 stub 補推 `$0` 統一框架 |
| ISR 沒保存/還原全部暫存器 | 被打斷的程式碼莫名其妙壞掉，極難查 | `pusha` + 段暫存器全存，嚴格逆序還原 |
| `lidt` 給錯位址或 limit 沒減 1 | 中斷一來就 triple fault 重開機 | `limit = sizeof(idt) - 1`、base 給線性位址 |
| `struct idt_entry` 沒 `packed` | 編譯器塞 padding，descriptor bytes 全歪 | `__attribute__((packed))` |
| fault 處理完直接返回 | eip 還指著出事指令，無限重複觸發 | trap 才能返回；fault 要修好原因或停機 |
| 進 C handler 前忘記 `cld` | 中斷若落在 DF=1 的窗口，gcc 的 `rep movs/stos` 反向寫記憶體，資料損毀極難查 | SysV ABI 要求 DF=0：`call` C 前 `cld`（原值在 eflags，`iret` 自動還原）|
| IDT 沒建好就 `sti` | 第一個中斷直接 triple fault | 這步全程 IF=0；`sti` 留到 Step 7 |

---

## 8. 小結與下一步

這一步 kernel 有了完整的例外處理骨架，你理解了：
1. IDT 的結構與載入(gate descriptor 8-byte 佈局、`0x8E`、`lidt` 與 limit-1)
2. 例外 vs 硬體中斷、trap vs fault 的本質差異（eip 指向哪裡決定能不能返回）
3. 為什麼 ISR 入口必須是組語（iret、全暫存器保存、error code 統一）以及
   stub → `isr_common` → C handler 的分層

**限制**：目前只能接 CPU 例外(0~31)；硬體中斷（鍵盤、計時器）還被關著(IF=0)，
而且 PIC 預設把 IRQ 疊在 8~15 號上、跟例外相撞，不能直接開。
→ **Step 7** 要 remap PIC 到 32~47、接上 PIT 計時器，讓第一個真正的硬體中斷跳起來。
