# Step 5 詳解 — VGA 文字模式驅動

> 本文詳解 vibeOS 的第五個里程碑：寫一個正式的 **VGA 文字模式驅動**，讓 kernel 能像
> 終端機一樣印字——支援座標、自動換行、捲動(scroll)、硬體游標。
> 對應檔案：`kernel/vga.h`、`kernel/vga.c`（新增）、`kernel/io.h`、`kernel/types.h`（新增）、
> `kernel/serial.h`、`kernel/serial.c`（新增）、`kernel/kernel.c`、`Makefile`。

---

## 0. 為什麼需要這一步？

Step 4 我們已經能跑 C，但「印字」是直接硬寫 `0xB8000`：沒有游標、不會換行、寫到第 25 列以後
就掉出畫面。要做互動式終端機（最終目標），必須先有一個像樣的螢幕輸出層，把這些細節包起來，
之後鍵盤、shell 才能單純地呼叫「印一個字」。

---

## 1. 三大核心觀念

### ① `0xB8000` — 記憶體映射的文字緩衝區
顯示卡開機預設是 80×25 文字模式，畫面內容直接對應到實體記憶體 `0xB8000` 起。
**寫這塊記憶體，畫面就立刻變**——不需要呼叫任何函式，這叫 memory-mapped I/O。

### ② 每格 2 bytes＝字元＋屬性，80×25
- 一格(cell) = 2 bytes：低 byte 是字元 ASCII、高 byte 是 **屬性(attribute)**。
- 屬性 byte：低 4 bits 前景色、高 4 bits 背景色（共 16 色）。
- 畫面 = 80 行 × 25 列 = 2000 格 = 4000 bytes。
- **座標換算**：第 `y` 列、第 `x` 行那一格的索引 = `y*80 + x`（單位是「格」）。
  用 `uint16_t*` 指 `0xB8000`，一次剛好讀寫一格，索引就是格號，最直覺。

### ③ 捲動與硬體游標
- **捲動**：寫到超過第 25 列時，把每一列往上搬一列、最後一列清空（像終端機那樣）。
- **硬體游標**：那個閃爍的方塊由顯示卡畫，位置要透過 **CRTC 控制埠 `0x3D4`/`0x3D5`** 設定。

---

## 2. 屬性 byte 與顏色

```
屬性 byte:  bit7 .... bit4   bit3 .... bit0
            └─ 背景色(4) ─┘   └─ 前景色(4) ─┘
```
16 色：0=黑 1=藍 2=綠 3=青 4=紅 5=洋紅 6=棕 7=淺灰 8=深灰 9=亮藍 … 15=白。

組一格內容：
```c
uint8_t  color = fg | (bg << 4);                 /* 屬性 byte */
uint16_t cell  = (uint8_t)c | ((uint16_t)color << 8);  /* 低 byte 字元、高 byte 屬性 */
```

> ⚠️ **忘了設屬性 → 黑字黑底看不到**。屬性 byte 若是 0（前景黑、背景黑），字寫上去也看不見。
> 所以 `vga_init` 一開始就設成「淺灰字、黑底」。

---

## 3. 硬體游標（CRTC 0x3D4 / 0x3D5）

CRTC 有一堆內部暫存器，存取方式是「**先把暫存器編號寫到 `0x3D4`(index)，再從 `0x3D5`(data)
讀/寫那個暫存器**」。游標相關的：

| 暫存器 | 用途 |
|:---:|------|
| `0x0A` | 游標起始掃描線；bit5=1 代表「關閉游標」 |
| `0x0B` | 游標結束掃描線 |
| `14` | 游標位置的高 byte |
| `15` | 游標位置的低 byte |

移動游標到 (row, col)：
```c
uint16_t pos = row * 80 + col;        /* 游標位置一樣用「格號」表示 */
outb(0x3D4, 14); outb(0x3D5, pos >> 8);    /* 高 byte */
outb(0x3D4, 15); outb(0x3D5, pos & 0xFF);  /* 低 byte */
```
開啟游標（清掉 `0x0A` 的 bit5，並設掃描線形狀）：
```c
outb(0x3D4, 0x0A); outb(0x3D5, (inb(0x3D5) & 0xC0) | 14);
outb(0x3D4, 0x0B); outb(0x3D5, (inb(0x3D5) & 0xE0) | 15);
```

---

## 4. 逐段解析 `vga.c`

**內部狀態**：游標在哪一格 + 目前顏色。
```c
static size_t  cursor_row, cursor_col;
static uint8_t cur_color;
```

**`vga_putchar`** 是核心——分類處理特殊字元，再處理換行與捲動：
```c
switch (c) {
case '\n': cursor_col = 0; cursor_row++;            break;  /* 換行 */
case '\r': cursor_col = 0;                          break;  /* 歸位 */
case '\b': if (cursor_col) cursor_col--;            break;  /* 退格（不抹字）*/
case '\t': cursor_col = (cursor_col + 8) & ~7;      break;  /* 跳到下個 8 的倍數欄 */
default:                                                    /* 一般字元 */
    VGA_MEM[cursor_row*80 + cursor_col] = make_entry(c, cur_color);
    cursor_col++;
}
if (cursor_col >= 80) { cursor_col = 0; cursor_row++; }  /* 自動換行 */
if (cursor_row >= 25) scroll();                          /* 滿了就捲動 */
update_hw_cursor();                                      /* 同步硬體游標 */
```

**`scroll`** 把第 1~24 列往上搬、最後一列清空：
```c
for (y = 1; y < 25; y++)
    for (x = 0; x < 80; x++)
        VGA_MEM[(y-1)*80 + x] = VGA_MEM[y*80 + x];   /* 上移一列 */
for (x = 0; x < 80; x++)
    VGA_MEM[24*80 + x] = make_entry(' ', cur_color); /* 清空最後一列 */
cursor_row = 24;
```

---

## 5. 模組化：kernel 開始長出結構

這一步順手把 kernel 拆成多個檔，建立日後成長的骨架：

| 檔案 | 角色 |
|------|------|
| `kernel/types.h` | 共用基本型別（`uint8_t`/`uint16_t`/`size_t`…）|
| `kernel/io.h` | `inb`/`outb`（I/O 埠存取，用 inline 組語）|
| `kernel/vga.h` / `vga.c` | VGA 文字驅動（介面 / 實作）|
| `kernel/serial.h` / `serial.c` | 序列埠 (COM1) 輸出，供 headless 觀察 |
| `kernel/kernel.c` | 進入點，呼叫驅動印字 |

Makefile 也改成「每個 `kernel/*.c` 都用一條 pattern rule 編譯」，再把所有 `.o` 一起連結：
```makefile
KERNEL_OBJS = build/kernel.o build/vga.o build/serial.o
build/%.o: kernel/%.c $(HEADERS)
	$(CC) $(CFLAGS) -c -o $@ $<
```
> 💡 連結時新版 `ld` 會對「可讀寫又可執行(RWX)的 LOAD segment」發警告。我們的開機映像是
> 程式碼+資料同在一塊、整塊載入，RWX 是必然且正確的，所以用 `--no-warn-rwx-segments` 關掉它。

---

## 6. 驗證（headless 怎麼「看」VGA 畫面？）

進 protected mode 後 VGA 寫的是記憶體 `0xB8000`，在 `-nographic` 下看不到。有兩條路：

**(A) 最省事：序列埠鏡像。** `vga_putchar` 每印一個字都會同步送一份到 COM1（見 `serial.c`），
所以把序列埠導到檔案就能直接讀到整串輸出，CI 也能據此驗證：

```bash
timeout 5 qemu-system-x86_64 -drive format=raw,file=build/os.img \
    -display none -serial file:/tmp/ser.txt
cat /tmp/ser.txt        # 會看到 banner、line 1~40、WRAP/tab/backspace 全部
```
> 注意序列埠是「邏輯輸出串流」，看不出捲動後畫面「現在長怎樣」（被擠掉的行仍在串流裡）。
> 要驗證捲動／換行的最終畫面狀態，用下面 (B)。

**(B) 看真正的畫面狀態：`pmemsave`。** 用 **QEMU monitor 的 `pmemsave`** 把 `0xB8000` 那
4000 bytes 倒出來，再每隔一個 byte 取字元，就能把當下畫面「印」出來檢查：

```bash
# 背景跑 QEMU，開一個 monitor 的 unix socket
qemu-system-x86_64 -drive format=raw,file=build/os.img -display none \
    -serial null -monitor unix:/tmp/q.sock,server,nowait &
sleep 2
printf 'pmemsave 0x000b8000 4000 "/tmp/vga.bin"\nquit\n' | nc -U /tmp/q.sock
# 然後每 2 bytes 取低 byte（字元），80 個一列印出來
```

倒出來的畫面（節錄）：
```
 0|line 22: the quick brown fox jumps      <- banner 與前 21 行已被捲掉
 ...
18|line 40: the quick brown fox jumps
19|WRAP demo -> this single logical line is intentionally wider than eighty columns   <- 第 80 欄
20| so the driver must wrap it. END        <- 自動換行到下一列
21|tab:    after-tab                        <- Tab 跳到第 8 欄
22|backspace!!                              <- backspaceXX\b\b!! 覆寫成 !!
23|VGA driver OK: 80x25, wrap, scroll, hw-cursor.
```
- 上方是 `line 22`～`line 40` → **捲動正確**（前面的都被擠掉）。
- 第 19/20 列 → **自動換行正確**（剛好在第 80 欄折行）。
- 第 21/22 列 → **Tab／退格正確**。 ✓

---

## 7. 常見錯誤總整理

| 錯誤 | 後果 | 正解 |
|------|------|------|
| offset 公式 `y*80+x` 算錯 | 字印到錯位置 | 記得單位是「格」，用 `uint16_t*` 索引就是格號 |
| 忘了屬性 byte（=0）| 黑字黑底，什麼都看不到 | `vga_init` 設預設色；每格都帶屬性 |
| 寫超出 80×25 邊界 | 踩到畫面外的記憶體 | `col>=80` 自動換行、`row>=25` 捲動 |
| 捲動時搬錯方向/漏清最後一列 | 畫面殘影、垃圾 | 由上往下搬、最後一列填空白 |
| 沒更新硬體游標 | 游標停在原地、與實際輸出不同步 | 每次 putchar 後 `update_hw_cursor` |
| 存取 CRTC 沒「先 index 再 data」| 寫錯暫存器 | 先 `outb(0x3D4, reg)`、再 `outb(0x3D5, val)` |

---

## 8. 小結與下一步

這一步 kernel 有了真正的螢幕輸出能力，你理解了：
1. VGA 文字模式的記憶體佈局（`0xB8000`、每格字元+屬性、80×25、座標公式）
2. 捲動與硬體游標（CRTC `0x3D4`/`0x3D5` 的 index/data 存取）
3. 把 kernel 拆成模組（`types.h`/`io.h`/`vga.*`）並用 pattern rule 建置

**限制**：現在只有「輸出」，還不能對外界事件做反應。
→ **Step 6** 要建立 IDT 與中斷處理框架，讓 CPU 能處理例外與（之後的）硬體中斷——這是接上鍵盤的前置。
