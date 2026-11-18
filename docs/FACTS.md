# 事實清單（寫作用，不進教材）

每章寫完追加查證到的事實。後面的章不得與這裡矛盾；推翻舊事實時回頭改舊章並在這裡註明。

## 環境（2026-11-18）

- Ubuntu 24.04.4 LTS；QEMU 8.2.2（Debian 1:8.2.2+ds-0ubuntu1.18）；SeaBIOS 1.16.3-debian-1.16.3-2（QEMU 內建）
- i686-elf-gcc 15.2.0、GNU binutils 2.45（i686-elf-as）、NASM 2.16.01，cross toolchain 在 `$HOME/opt/cross/bin`
- `~/.bashrc` 沒有把 cross toolchain 放進 PATH；run.py 自己加。教材在 index 與 Step 0 叫讀者加。

## 各章釘的 commit

| 章 | commit | 說明 |
|---|---|---|
| 預備 A | — | 範例 docs/examples/pa/（rev=WT）；repo 節錄 boot.S@a12b06b、boot.S@cc48004、stage2.S@b07b008 |
| Step 0 | 2ccc31d | build-gcc.sh 補註解版（e32993c 是 Step 0 原始 commit） |
| Step 1 | a12b06b | |
| Step 2 | cc48004 | 1f13e06 + 註解補充（數字標籤說明），行為不變 |
| Step 3 | b07b008 | |
| Step 4 | 8400964 | |
| Step 5 | c49dd25 | |
| Step 6 | 338e072 | |
| Step 7 | a1a3f28 | |

## 名詞首見處（章、小節）

| 名詞 | 首見 | 備註 |
|---|---|---|
| AT&T / Intel 語法 | 預備 A A.1、A.3 | |
| operand-size prefix 0x66 | 預備 A A.2 | |
| little-endian | 預備 A A.1 ② | |
| 段:偏移、實體位址 | 預備 A A.4 | |
| A20（名稱） | 預備 A A.4 ④ | 機制在 Step 3 |
| selector（名稱） | 預備 A A.4 說明框 | 機制在 Step 3 |
| ZF / CF / IF / DF | 預備 A A.5 | |
| 數字標籤 1b / 2f | 預備 A A.5 | repo 從 Step 2（cc48004）起使用 |
| directive（假指令）、location counter `.` | 預備 A A.6 | |
| push/pop/call/ret/pusha/popa、堆疊往低位址長 | 預備 A A.7 | |
| xxd、objdump -m i8086、as -al | 預備 A | |

## 查證到的數字

- first.S 組出 16 bytes：`fa 31 c0 8e d8 bc 00 7c fb b4 0e b0 41 cd 10 f4`；NASM（first.asm）組出逐 byte 相同。
- `.code16` 的 `movl $1,%eax` = `66 B8 01 00 00 00`（6 bytes）；`.code32` 的 = `B8 01 00 00 00`（5 bytes）；`.code32` 的 `movw` 要 `66`。
- 不加 `-m i8086` 反組譯 first.o：`bc 00 7c fb b4` 被解成 `mov $0xb4fb7c00,%esp`。
- labels.S：`jz 2f` = `74 04`、`jmp 1b` = `EB F7`、`.asciz "OK"` = `4F 4B 00`、`.word 0xAA55` = `55 AA`。
- GAS 錯誤訊息：`` Error: `%al' not allowed with `movw' ``。
- repo 組語的指令與假指令出現次數（a1a3f28，boot.S + stage2.S + isr_stubs.S，粗略 grep，註解剝除不完全，**不要寫進頁面當精確數字**）：movw 26、movb 14、jmp 10、movl 8、call 7 …；.byte 10、.set 7、.global 7、.word 6、.asciz 5 …。沒有乘除法、沒有 base,index,scale 定址。

## 文件與程式不一致（repo 不改，寫進章）

1. `boot.S` 第 62–63 行附近的註解「讀 2 個磁區(1024 bytes) 到 0x7E00 → 0x7E00~0x8200」：Step 2/3 正確（KERNEL_SECTORS=2）；Step 4（8400964）起 KERNEL_SECTORS=8、Step 6（338e072）起 16，註解沒改。→ Step 4 或 Step 6 的章寫說明框。
2. ROADMAP Step 4 寫 kernel 放 0x100000、Multiboot header；實際 kernel 連結在 0x7E00 之後（stage2.ld）。→ Step 4。
3. ROADMAP PR #0 寫裝 nasm；repo 全部 GAS。→ 預備 A A.8（已寫）。
4. kernel.c 印的名字是 `vibeOS` 不是 `myVibeOS`（瑣碎，可不寫）。

## 實測現象（還沒寫進章）

- Step 7（a1a3f28）的 serial 輸出：`Stage2 (real mode): ... entering protected mode..[PM] 32-bit ...` —— 訊息原文結尾是 `...\r\n`，serial 上少了最後一個 `.` 和 CRLF，`[PM]` 直接接在後面。推測：SeaBIOS 把 int 0x10 的輸出鏡像到 serial 時有緩衝，切 protected mode 前沒送完。**機制待 Step 3 查證**（VGA 畫面上應該是完整的）。
- QEMU `-nographic` 的輸出開頭有 ESC 控制碼（`ESC c`、`ESC [?7l`、`ESC [2J`）與 iPXE 的 `Press Ctrl-B ...\r<空白>\r` 自我擦除行；run.py 的正規化會讓這行變空白。
- `timeout 4` 的 Step 7 只來得及印到 tick=300（QEMU + SeaBIOS 開機約 1 秒）。
