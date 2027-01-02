# 事實清單（寫作用，不進教材）

每章寫完追加查證到的事實。後面的章不得與這裡矛盾；推翻舊事實時回頭改舊章並在這裡註明。

## 環境（2026-11-18）

- Ubuntu 24.04.4 LTS；QEMU 8.2.2（Debian 1:8.2.2+ds-0ubuntu1.18）；SeaBIOS 1.16.3-debian-1.16.3-2（QEMU 內建）
- i686-elf-gcc 15.2.0、GNU binutils 2.45（i686-elf-as）、NASM 2.16.01，cross toolchain 在 `$HOME/opt/cross/bin`
- `~/.bashrc` 沒有把 cross toolchain 放進 PATH；run.py 自己加。教材在 index 與 Step 0 叫讀者加。

## 環境（2026-12-19，Step 8 起）

- Ubuntu 24.04.5 LTS 的雲端環境；QEMU 8.2.2（Debian 1:8.2.2+ds-0ubuntu1.20）。
- **沒有**從原始碼編的 i686-elf-gcc：`scripts/host-toolchain.sh "$HOME/opt/cross/bin"` 放的替身
  （系統 gcc 13.3.0 + `-m32 -march=i686 -fno-pie -fno-pic -fno-stack-protector -fcf-protection=none
  -fno-asynchronous-unwind-tables`、`as --32`、`ld -m elf_i386 --no-warn-execstack`，binutils 2.42）。
  章的頁尾用 book.py 的 `tools=TOOLS_SHIM` 標出來。
- 2026-12-20 起 CI（.github/workflows/boot.yml）照 Step 0 從原始碼編 binutils 2.45 + gcc 15.2.0，`$HOME/opt/cross` 用 actions/cache 存（第一次編約 12 分鐘）。
  寫作機器連不到 ftp.gnu.org，所以真工具鏈的實跑輸出是在 CI 上跑出來、推到暫時分支再拿回來的。
- 同一份 Step 7 原始碼：替身 payload 5851 bytes，真工具鏈 5915 bytes；開機輸出逐行相同。
- 看圖：沒有 Chrome；用 rsvg-convert 把頁面裡的 SVG 套上 CSS 變數轉 PNG 來看（寫作機器上的小腳本，不進 repo）。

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
| Step 8 | 5610584 | PR #17 的 squash commit；寫的時候用替身，輸出 2026-12-20 用真工具鏈重跑 |
| Step 9 | af1e44d | PR #19 的 squash commit；寫的時候用替身，輸出 2026-12-20 用真工具鏈重跑 |
| Step 10 | e4cfd88 | PR #21 的 squash commit；寫的時候用替身，輸出 2026-12-20 用真工具鏈重跑 |
| Step 11 | 073909c | PR #23 的 squash commit；寫的時候用替身，輸出 2026-12-20 用真工具鏈重跑 |
| Step 12 | 9ee6b97 | PR #25 的 squash commit；寫的時候用替身，輸出 2026-12-20 用真工具鏈重跑 |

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

## Step 0 查證（2026-11-18）

- binutils 2.45 從零建置（含下載）47.3 秒；build-gcc.sh（gcc 15.2.0 + libgcc，含 46 秒下載 96.3 MB）real 6m19.7s、user 50m8s、sys 2m58s，12 核心。腳本註解寫「約 8–15 分鐘」→ 這台更快，章裡照實寫。
- binutils 裝出 16 個工具（i686-elf-addr2line … strip）。
- 系統 gcc：`x86_64-linux-gnu`；hello.c → ELF64 / X86-64 / interpreter /lib64/ld-linux-x86-64.so.2 / NEEDED libc.so.6。
- i686-elf-gcc：`i686-elf`；`stdio.h`、`string.h` 找不到；gcc 附的標頭（不含 *intrin*）23 個，含 stdint.h、stddef.h、stdbool.h、stdarg.h、limits.h、float.h。
- div64.c：目的檔 `U __udivdi3`；`i686-elf-ld` 連結失敗 `undefined reference to `__udivdi3'`；gcc driver `-nostdlib ... -lgcc` 成功，`__udivdi3` 在 0x08048090（預設 text 位址 0x08048000）。
- **repo 從來沒有連結 libgcc**（Makefile 直接 `$(LD)`，無 -lgcc）；目前 kernel 沒有 64-bit 除法。
- **Step 1–3 的 Makefile 用系統的 `as --32`、`ld -m elf_i386`、`objcopy`**；Step 4（8400964）起才換成 i686-elf-*。
- gcc `--enable-languages=c,c++`，repo 沒有 C++。

## Step 1 查證（a12b06b，2026-11-18）

- boot.bin：程式碼 0x00–0x21（34 bytes）、msg 0x22–0x2E（13 bytes）、共 47 bytes；0x2F–0x1FD 補 0（463 bytes）；0x1FE `55 aa`。
- nm：_start 7c00、print_loop 7c10、halt 7c1e、msg 7c22；.text 0x7c00 大小 0x200。boot.elf 3948 bytes、boot.o 1064 bytes。
- QEMU 重置（-S）：EIP=0000fff0、CS=f000 base ffff0000、CR0=60000010、**A20=1（QEMU 一開機 A20 就是開的）**。
- **serial 上 `Hello, OS` 少了最後的 `!` 與 CRLF**；把 halt 的 cli 換成 sti → 完整。推論：SeaBIOS 的 serial 鏡像在中斷時才把剩下的字送出（沒讀 SeaBIOS 原始碼確認）。Step 7 的 `mode..[PM]` 是同一個現象。
- 簽名改 00 00：`Boot failed: not a bootable disk` → Floppy → DVD/CD → iPXE。
- 連結位址改 0：msg=0x22，**什麼都沒印**；0x20 起 IVT bytes `a5 fe 00 f0 87 e9 00 f0`（int 8 = F000:FEA5），0x22 是 0x00。
- 程式超過 510：GAS **只警告** `.space, .nops or .fill with negative value, ignored`；Makefile 檢查擋下 `ERROR: boot.bin is 549 bytes, expected 512`。
- Makefile `AS = as   # 註解`：GNU make 把 # 前的空白算進值，指令顯示成 `as                     --32`。

## Step 2 查證（cc48004，2026-11-18）

- os.img = 512 + 1024 = 1536 bytes；stage2.bin 開頭 `be 21 7e e8 0a 00 be 00 80 …`，記憶體 0x7E00 相同；0x8000 是 "Stage2: this tex…"。
- KERNEL_SECTORS=1：第二行不見，0x8000 起 16 bytes 全 0（stage2.S 註解的預測在 QEMU 成立）。
- 只拿 boot.bin（512 bytes）當硬碟：`Stage1: DISK READ ERROR`（重試 3 次）。
- `-drive if=floppy ... -boot a`：從軟碟開機成功（DL=0x00）；DL 寫死 0x80 → 軟碟開機時 DISK READ ERROR。
- Makefile 只檢查 stage2.bin 是 512 的非零倍數，不檢查和 KERNEL_SECTORS 一致；Step 4（8400964）改成 STAGE2_SECTORS 補零＋超過就報錯。

## Step 3 查證（b07b008，2026-11-18）

- stage2.bin 仍 1024 bytes（.org 1024）；protected_mode_entry 0x7E3C、gdt_start 0x7E78、gdt_code 0x7E80、gdt_data 0x7E88、gdt_descriptor 0x7E90。
- GDT bytes：null 8×00；code `ff ff 00 00 00 9a cf 00`；data `ff ff 00 00 00 92 cf 00`；descriptor `17 00 78 7e 00 00`。
- 切換後 info registers：EIP=7e71（HLT=1）、CS=0008 base 0 limit ffffffff attr cf9a（CS32）、SS/DS=0010 attr cf93、GDT=7e78/17、CR0=00000011、A20=1。
- VGA：`[PM] 32-bit protected mode active!` 寫在第 0 列，蓋掉 SeaBIOS 版本字串（剩 `3-2)`），`\r\n` 畫成 ♪ ◙；real mode 最後一則訊息在 VGA 上完整，serial 上少最後 `.`＋CRLF。
- 拿掉 ljmp：正常跑 5 秒重開機 23 次；`-no-reboot -d int,cpu_reset`：v=0d e=7c04 → v=08 e=0000 → Triple fault（QEMU 結束碼 0）。機制（ret 彈錯、IDTR 是 IVT）為推論。
- A20 probe（寫 FFFF:0510 讀 0000:0500）：預設 A20 on → 不同；port 0x92 清 bit1 → 繞回，但仍能進 PM（所有位址 < 1MB）。enable_a20 在 QEMU 上直接走 jnz（已開）。
- probe 插在 msg_rm: 前面時要加 .code16（第一次漏了 → 整個錯位，連 [PM] 都沒印）。

## Step 4 查證（8400964，2026-11-18）

- stage2.bin payload 408 bytes → 補零 4096（8 磁區）；os.img 4608。
- nm：_stage2 7e00、protected_mode_entry 7e3c、kernel_main 7f20、__bss_start = __bss_end = 7f98（**.bss 空**）；.text 7e00 size 0x16b、.rodata 7f6c size 0x2c（43 字元字串＋NUL）。
- call kernel_main = `e8 9a 00 00 00`（7e81，下一條 7e86 + 0x9a = 7f20）；rep stosb 的 ECX = 0。
- 加 64 KB 全域 big（.bss 7fc0–17fc0）＋拿掉 rep stosb ＋ -device loader 把 0x10000 起填 0xFF：big[60000] 仍是 0；`xp 0x16a20` 重置時 0xff、開機 2 秒後 0x00 → **SeaBIOS POST 清掉低位記憶體**。static 的 big 會被 -O2 整個最佳化掉（要用全域）。
- .bss 非空時 i686-elf-ld 警告 `LOAD segment with RWX permissions`；Step 5（5285ef1）的 Makefile 加 --no-warn-rwx-segments。
- cdecl.c（-O2）：push $3/$2/$1、call（R_386_PC32 add3）、add $0x10,%esp、回傳 eax；add3 從 8/0xc/0x10(%ebp) 讀；i686-elf-gcc -O2 仍保留 frame pointer。
- kernel.c 第 8、18 行註解「freestanding 不保證有 stdint.h」與 C 標準及 Step 0 實測不符 → Step 4 warn 框；Step 5 types.h 註解已改正。

## Step 5 查證（c49dd25，2026-11-18）

- vga.c / serial.c / io.h / types.h / vga.h / serial.h 在 c49dd25 與 a1a3f28 完全相同。
- stage2 payload 1828 bytes（8 磁區）；kernel 印 47 列 → VGA 最上面是 line 22；0xB8000 = `6c 07 69 07 6e 07 65 07 20 07 32 07 32 07 3a 07`。
- serial 上完整 47 行（WRAP demo 一行、backspace!!）；VGA 截圖：WRAP 在第 80 欄折行、tab 到第 8 欄、游標綠色（捲動時用 cur_color 填空白）、[PM]/[C] 被 vga_init 清掉。
- objdump：outb(0x3D4…) → `mov $0x3d4,%edx; out %al,(%dx)`；serial 0x3F9/0x3FB 也走 DX。
- serial.c:24 MCR 0x0B 註解「RTS/DSR」應為 DTR/RTS/OUT2 → Step 5 warn 框。
- 94dd822 commit 訊息：Step 5 第一版拿掉 COM1 輸出導致 headless 驗證失效（regressed），review 補 serial.c 鏡像 → 常見錯誤素材。
- run.py 正規化加上 BS（左移一格）；step01/nosig 第 28 行（iPXE 用 BS 擦掉 Press Ctrl-B）跟著變，不在頁面引用範圍內。

## Step 6 查證（338e072，2026-11-18）

- idt.c / isr.c / isr.h / idt.h 在 338e072 與 a1a3f28 相同；isr_stubs.S 在 Step 7 加了 IRQ 部分。
- payload 4481 bytes → 16 磁區；KERNEL_SECTORS / STAGE2_SECTORS = 16。
- int3 在 0x7F93（cc），handler eip=0x7F94；div %ecx 在 0x7FCB，handler eip=0x7FCB。
- dump：esp=0x8FFE0（與 QEMU -d int 的 SP 相同 → +20 正確）、ebp=0x8FFF8、edi=0x97E0（rep stosb 留下的 __bss_end）、eflags=0x46。
- isr0 0x892C、isr3 0x8947、isr8 0x8974；idt 0x8FE0（.bss，b）；IDTR=8fe0/7ff；gate0 bytes `2c 89 08 00 00 8e 00 00`。
- ISR_NOERR 0 → ISR_ERR 0：err=0x7FCB（eip）、eip=0x8（cs）、cs=0x46（eflags）、eflags=0x8C68、esp 差 4。
- iret → ret：**沒有 triple fault**（timeout 124），兩個測試輸出與正確版相同；kernel_main 有 frame pointer（push ebp / leave），~~leave 還原 ESP~~（2026-12-27 更正：leave @0x7FDC 沒有執行到，dump 的 esp 少 8；沒人用到而已）。EFLAGS 沒還原（IF 本來就是 0 所以看不出）→ Step 7 驗證「ret 讓 IF 停在 0、tick 只跳一次」。

## Step 7 查證（a1a3f28，2026-11-18）

- payload 5915 bytes（16 磁區）；timeout 8 → tick=100…500、PASS。
- info pic：pic0 irq_base=20 imr=fe isr=00；pic1 irq_base=28 imr=ff。
- 前處理後 `pushl $(32 + \n)`；irq0 = push $0x0、push $0x20、jmp irq_common；pic.o 的 out 用立即數（$0x20、$0x80、$0xa0）。
- 拿掉 EOI：4 秒後 ticks=1（註解預測成立）。
- 不 remap：sti 後 `EXC 0x8 Double Fault err=0x80E1 eip=0x8`（IRQ 不推 error code，isr8 是 ISR_ERR → 錯一格）。
- 拿掉 volatile：照常運作（主迴圈 call pit_ticks @0x80e1，跨檔函式呼叫迫使重讀）→ 註解的預測在這組條件下不成立，但 inline/LTO 時會（2026-12-27 更正：只 inline 不會，迴圈裡 basic asm 的 hlt 逼 gcc 重讀；hlt 也改成 extended asm 才卡住）。
- stub 用 ret：ticks=1、EIP=0x80e1 HLT=1、EFL=0x93（IF=0）→ Step 6 預告成立。
- 除數 11931 → 100.0069 Hz；除數 0 = 65536 → 18.2065 Hz。
- Step 3 原本寫「Step 6 會再看到 triple fault（建 IDT 前開中斷）」→ Step 6 沒有這個實驗，已改成指向 Step 6 的目的與 Step 7 的 noremap 實驗。

## Step 8（2026-12-19，替身工具鏈）

- payload 7637 bytes（自審修正後；16 磁區 = 8192，只剩 555 bytes；定稿後是 7797，剩 395）→ Step 9 要加大 STAGE2_SECTORS / KERNEL_SECTORS。
- `sendkey shift-h` → `2a 23 a3 aa`（按下依序、放開反向）；按住約 100 ms。
- 打完 Hello, World! + Enter：33 scancodes（17 make、16 break）——統計只算取出過的；read_line 取到 Enter 的 make
  就返回，Enter 的 break 還沒被取出（自審指出：原本寫成「break 還沒到」的時間問題，不對）。
  期望檔最初寫 34/17/17，第一次跑就紅，改成 33/16（章 8.6 寫了）。
- Pause 鍵：QEMU 送 `e1 1d 45 e1 9d c5`（沒有放開碼）；0xE1 也是前綴，統計不算 break（自審修正）。
- `info pic`：pic0 imr=fc；按一下 a：`info irq` 的 isa-i8259 IRQ1 = 2、IRQ0 = 389／390（兩次實跑，約 4 秒）。
- IRQ1 不讀 0x60：按 a、b、c 三鍵（6 個 scancode）IRQ1 只觸發 1 次，之後沒反應。
- 不分 make/break：`HHeelllloo,,  WWoorrlldd!!`。
- ↑、Caps、Shift+A、A、Caps、Enter → `aA`；15 scancodes（7 make、6 break）；`e0 48 e0 c8 3a ba 2a 1e 9e aa 1e 9e 3a ba 1c`。
- `-nographic` 打字進 COM1，kernel 沒反應；`-display curses`（tmux 實測）打 `Hi there` + Enter 有回顯，10 make / 9 break。
- curses 模式離開：Esc、2 → monitor → quit（實測 QEMU 以結束碼 0 退出）。
- Caps Lock 長按（typematic）的重複 make：QEMU sendkey 不模擬，沒有重現過，章裡標推論。

## Step 9（2026-12-19，替身工具鏈）

- payload 10167 bytes → 16 磁區放不下，改 32（Makefile STAGE2_SECTORS、boot.S KERNEL_SECTORS）。
- QEMU 128 MiB 的 E820：**7 筆**（期望檔原本照常見資料寫 6 筆，第一次跑就紅）：
  0–0x9fbff usable、0x9fc00–0x9ffff、0xf0000–0xfffff、0x100000–0x07fdffff usable、0x07fe0000–0x07ffffff、
  0xfffc0000–0xffffffff、0xfd00000000–0xffffffffff（4 GB 以上，reserved）。
- `xp /6xw 0x508`：`0 0 0x9fc00 0` / `1 1`；0x568（第 4 筆）`0x07fe0000 0 0x20000 0` / `2 1`。
- __kernel_end = 0xAEF0、__bss 0xA5C0–0xAEF0、kernel_main 0x7F70；bitmap 4092 bytes 在 0xB000。
- 空頁框 32480（126 MB）/ 總 32736；第一頁 0x100000；reuse、double free 被拒、計數回到 32480。
- -m 512：[3] 到 0x1ffdffff，130784 / 131040，bitmap 16380。-m 5G：8 筆，usable 到 0xbffdffff，4 GB 以上 2 GB usable 被忽略；
  786144 / 786400，bitmap 98300。
- 不保留 1 MB（自審後的版本：改 frame_allocatable 的規則 1）：32639（+159 = 0–0x9E 頁），第一頁 0x00000000，
  reuse 與 double free 仍正確（兩邊同一個函式），只因第一頁是 0 而 FAIL。
  （自審前的版本 free 端另有「1 MB 以下不收」，兩套規則不一致，reuse 也錯；那次不算數，已改寫。）
- 假地圖（tools/step09_fakemap.py）：usable 1–15 MB、reserved 15–16 MB、usable 16–64 MB、重疊 reserved 60–61 MB。
  自審前：free(0xF00000) 被接受、60–61 MB 的頁被配出去，15872 頁；自審後：兩者都拒絕，15616 頁（少 256 頁）。
- payload 自審後 10183 bytes。
- protected mode 下 int $0x15 → `EXC 0x15 Control Protection (#CP) eip=0x8059`（objdump：int 在 0x8057）。
- 沒有 `--param=min-pagesize=0`：gcc 13 對 0x500 的存取報 -Warray-bounds（開發時真的遇到）。

## Step 10（2026-12-19，替身工具鏈）

- payload 12410 bytes（自審後；32 磁區夠）；bitmap 隨 kernel 變大移到 0xC000（VGA 截圖可見）。
- PD 0x100000、PT(0–4MB) 0x101000、①資料頁 0x102000、PT(768) 0x103000、④需求頁 0x104000、PT(832) 0x105000。
- `xp`：PDE[0]=0x00101023、PDE[768]=0x00103023、PDE[832]=0x00105023、PT768[0]=0、PT768[1]=0x00102023、0x102000=0xcafebabe。
  0x20 = A 位元，CPU 自己設；PTE[1] 只讀過，D 沒設。
- `info mem`：0–0x400000 -rw、0xc0001000 一頁、0xd0000000 一頁。CR0=0x80000011（WP=0）、CR2=0xd0000000、CR3=0x00100000。
- 不做一對一映射：-d int 記 #PF（old 0xffffffff）→ #PF（old 0xe，升級 #DF）→ #PF（old 0x8）→ Triple fault；序列埠停在 identity-mapped 那行。
- 解除後讀 0xC0000000：有 invlpg → #PF err=0x0 eip=0x815E；拿掉 unmap_page 的 invlpg → 讀到 0xcafebabe（QEMU TCG）。
- 唯讀頁（flags=0）在 CR0.WP=0 時 ring 0 照寫；開 WP 後 #PF (protection, write, kernel) err=0x3。

## Step 11（2026-12-19，替身工具鏈）

- payload 15836 bytes（自審後）：32 磁區（16384）只剩 548 bytes，Step 12 要加磁區。bitmap 移到 0xD000。
- 期望檔寫錯一處：中間指標原本寫 0xe0000018（a+8），程式用 c+8 → 0xe00000b8。其餘位址照算的一次就對。
- 自我測試做完：info mem e0000000–e0003000；info tlb e0000000→0x106000、e0001000→0x108000、e0002000→0x109000（PT 在 0x107000）。
- x /4xw 0xe0000000：f2eeb10c 00002ff0 0 0；0xe0000020：857e7770…（big 的 i*7 資料，舊 b 標頭被蓋）；
  0xe0002720：0 000008d0 e0000000 0（合併後 magic 清 0，其餘留著）。
- 拿掉合併：free all → 5 blocks、4016 bytes（NOT coalesced，heap_walk 回 −2）；kmalloc 4000 → 0xe00000e0、heap 長到 2 頁；FAIL。
- 寫 20 bytes 進 kmalloc(10)：b 的 magic 被蓋，kfree 報 header corrupted；自審後 kmalloc 50 走到 b 就斷 → 回 0（自審前是 0xe00000e0）；heap_walk 停在 b，FAIL。
- 自審手動實驗：b 的 size 寫成 0xFFFFFFF0，修正前 kmalloc(10000) 讓 heap 長到 1024 頁；加 block_ok 後印 corrupted、回 0。
- round_up 改 4：b=0xe000002c、c=0xe00000a0，NOT aligned。

## Step 12（2026-12-19，替身工具鏈）

- payload 17760 bytes → STAGE2_SECTORS / KERNEL_SECTORS 32 → 48（讀到 0xDE00，沒跨 64 KB 邊界）；自審後 17824。
- 期望檔先寫、一次就綠（紅：期望第 34 行 shell: type help…）。按鍵測試約 14 秒 → CI 的 -t 12 改 20；自審加一行（太多參數，紅：期望第 52 行）後約 17 秒 → 25。
- mem：32470 free frames（32480 − 6 分頁 − 4 heap）、heap 3 pages、2 blocks、12176 bytes free（行緩衝區 65 → 80 + 16）。
- uptime 約 950 ticks（每次不同，期望只比對開頭）。
- 序列埠上 Backspace 是原始的 08 20 08；run.py 存檔時照終端機規矩處理，boot.txt 顯示 echo abcd。
- Backspace 只印 \b：VGA 第 22 列是 vibeOS> echo abdx（多一個 x），執行結果 abd；照常是 echo abd。
- 不限行長、打 100 個 a：mem 報 1 block、0 bytes free（heap corrupted!）；照常只收 64 個。
- reboot（-no-reboot -d cpu_reset）：QEMU 結束碼 0，CPU Reset 2 次（兩次都是開機時的；不打 reboot 也是 2），最後一行 rebooting...。

## 文件與程式不一致（repo 不改，寫進章）

1. `boot.S` 第 62–63 行附近的註解「讀 2 個磁區(1024 bytes) 到 0x7E00 → 0x7E00~0x8200」：Step 2/3 正確（KERNEL_SECTORS=2）；Step 4（8400964）起 KERNEL_SECTORS=8、Step 6（338e072）起 16，註解沒改。→ Step 4 或 Step 6 的章寫說明框。
2. ROADMAP Step 4 寫 kernel 放 0x100000、Multiboot header；實際 kernel 連結在 0x7E00 之後（stage2.ld）。→ Step 4。
3. ROADMAP PR #0 寫裝 nasm；repo 全部 GAS。→ 預備 A A.8（已寫）。
4. kernel.c 印的名字是 `vibeOS` 不是 `myVibeOS`（瑣碎，可不寫）。
5. boot.S（a12b06b）第 6 行「CPU 從固定位址 0xFFFF0 開始執行 BIOS」：real mode 算法；實際第一次取指令在 0xFFFFFFF0（CS base=ffff0000）。→ Step 1 說明框（已寫，非 warn）。
6. build-gcc.sh「12 核心約 8–15 分鐘」→ 實測 6m20s（含下載）。→ Step 0（已寫）。
7. **我這次改寫引入的**：HEAD 的 stage2.S:52、stage2.S:128、build-gcc.sh:8 註解指向 docs/step3-detail.html、docs/step0-detail.html，ROADMAP 也寫 stepN-detail.html；舊版搬到 docs-old/ 之後這些路徑失效。→ 2026-11-18 使用者同意，已改成 docs/step03.html#a20、#gdt 與 docs/step00.html#binutils（只改註解，一行換一行）。

## 實測現象（還沒寫進章）

- （已寫進 Step 1、Step 3）serial 少最後 3 個 bytes 的現象：每次都是最後一個可見字元＋CRLF。
- QEMU `-nographic` 的輸出開頭有 ESC 控制碼（`ESC c`、`ESC [?7l`、`ESC [2J`）與 iPXE 的 `Press Ctrl-B ...\r<空白>\r` 自我擦除行；run.py 的正規化會讓這行變空白。
- `timeout 4` 的 Step 7 只來得及印到 tick=300（QEMU + SeaBIOS 開機約 1 秒）。

## Step 8–12 改用真工具鏈重跑（2026-12-20）

CI（binutils 2.45 + gcc 15.2.0）重跑 pa、Step 0（不含 path: system 的兩支）到 Step 12 的全部實跑：
- pa、Step 0–7：.txt 只有 QEMU 被 timeout 結束時印的 pid 不同，其餘逐字相同 → 沒換檔。
- Step 8–12：五個釘選 commit 都 make 成功、qemu-check 全過。payload（真 / 替身）：
  Step 8 7797 / 7637（剩 395）、Step 9 10247 / 10183、Step 10 12506 / 12410、Step 11 15804 / 15836（剩 580）、Step 12 17920 / 17824。
- 其他變化：Step 9 int15 的 #CP eip 0x8057（替身 0x8069）、ebx 0x7E00；Step 10 tlb／wp 的 #PF eip 0x83A5／0x82CB；
  gcc 警告的引號變成 ASCII 的 '…'；Step 8 irq 389 次、Step 12 uptime 965 ticks（時間本來就每次不同）。
- 頁框 bitmap 的位置（payload 結尾的下一頁）兩套工具鏈相同，VGA 截圖沿用。

## Step 1 補圖（2026-12-20）

- 新實跑 step01/bda（a12b06b，系統 as/ld，本機跑）：BDA 0x413 = 0x027F（639 KB）、0x40E = 0x9FC0（EBDA 從 0x9FC00 起）、0x7DFE = 55 aa。
- 圖由 docs/_build/tools/svg_step01.py 產生（共用 tools/svgkit.py），寫進原稿的 <!--gen:id--> 標記之間。

## Step 13（2026-12-20，替身工具鏈）

- payload 22564 bytes（替身），48 個磁區（24576）以內。`struct task` 40 bytes（kmalloc 湊成 48）。
- 自我測試：A pid 1、B pid 2、C pid 3、D pid 4；30 個 tick 內 C、D 各被換進來 2 次、kernel 開機以來 6 次。
- heap：4 個 task 各 48+16 與 4096+16 bytes，共 16704 > 12272，長到 4 頁；回收後一塊 16368，shell 行緩衝區之後 16272；空頁框 32469。
- 實驗：先 schedule 後 EOI → `pic0: irr=01 imr=fc isr=01`、EIP=0x7f80、EFL 的 IF=1；trampoline 不 sti → IF=0；task_c 在 0x7f80（替身）。EFL 的算術旗標（PF、AF）每次跑都不同（0x202／0x206、0x12／0x02），章裡只講 IF。

## Step 14（2026-12-20，替身工具鏈）

- payload 25020 bytes（替身），62 個磁區（31744）；`build/ring3.bin` 67 bytes，main 在 0x40000014、`cli` 在 0x40000039、讀 0x100000 在 0x4000003c。
- monitor：`CS =001b 00000000 ffffffff 00cffa00`、`SS =0023 ... 00cff300`、`TR =0028 0000e6a0 00000067 00008900`、CPL=3、EIP=0x40000022。
- 空頁框 32468（比 Step 13 少 1：0x40000000 那一區的 page table）。
- 實驗：esp0 不更新 → #GP eip=0x0008FF2D（之前一次跑出 #PF at 0x02000000、eip 0x8FF2F：結果會變，章裡只說「跳進堆疊」）；cs 推 0x18 → #GP err=0x18。

## Step 15（2026-12-20，替身工具鏈）

- payload 27908 bytes（替身），62 個磁區（31744）以內。`build/hello.bin` 645 bytes：`_start` 在 0x40000000、`main` 在 0x40000080、字串常數從 0x400001ff 起。
- 開機自我測試裡 hello 是 pid 7，shell 的 `run hello` 是 pid 8；結束碼都是 7。
- 實驗：0x80 設成 DPL 0 → `#GP`、eip 0x400000A6、error code 0x402（(0x80 << 3) | 2）、結束碼 -1；sys_write 不檢查 → 印出 `#^P^P^@`（page directory[0] = 0x00101023），接著 kernel 讀 0x40300000 → #PF 停機；忘了寫 regs->eax → `my pid is 2`、write 回 1、syscall 99 回 99，結束碼仍是 7（exit 用 ebx）。

## Step 16（2026-12-20，替身工具鏈）

- payload 33000 bytes（替身），補零到 128 個磁區（65536）；os.img 197120 bytes = 1 + 128 + 256 個磁區。`__kernel_end` = 0x124A0。
- kernel 分五次讀：段 0x07E0 起 32 個、0x0BE0 起 32 個、0x0FE0 起 1 個（到 0x10000）、0x1000 起 32 個、0x1400 起 31 個；RAM disk 從 0x6000 起八次各 32 個。
- fs.img：256 個磁區、249 個 cluster、資料區從磁區 7 起；NOTES.TXT 1600 bytes 在 cluster 2 9 16 23，README.TXT 131 bytes 在 cluster 30，EMPTY.TXT 0 bytes 沒有 cluster。FAT 的 byte 0–5 是 `f8 ff ff 09 00 00`，byte 13–14 是 `00 01`（第 9 項 = 16）。NOTES 的目錄項在 byte 1632（根目錄的第 3 項，從 0 算起）。
- 實驗：62 個磁區 → `ERROR: stage2 image is 33000 bytes > 31744`；c + 1 → 第 10 行 `an even entry take` 之後全是 0；奇數項取低 12 位 → `2 9 256`；不跳過 → `VIBEOS 0, M-eLDFILE.TXT 0, ...`。

## Step 17（2026-12-20，替身工具鏈）

- payload 36668 bytes（替身），128 個磁區以內。HELLO.ELF 5132 bytes（text 0x285，data 段空的），COUNTER.ELF 8700 bytes：text 0x1000 起 0x153 bytes → 0x40000000（R E），data 0x2000 起 4 bytes → 0x40001000、memsz 0x820（RW）；`value` 0x40001000、`zeros` 0x40001020。ELF 標頭：phoff 52、phentsize 32、phnum 2、shoff 0x20bc。
- mkfat：HELLO.ELF cluster 37 起、COUNTER.ELF 114 起、BAD.ELF 233 起（會繞回 5）、EVIL.ELF 61 起；文字檔的 cluster 和 Step 16 一樣。
- pid：hello 7、兩份 COUNTER 8 與 9、shell 的 run hello 10。`mem` 32468、heap 4 頁 2 塊 16272 bytes（和 Step 15、16 一樣）。
- 實驗：共用 page directory → 兩份都回傳 9；不換 CR3 → `#PF at 0x40000000 (not-present, read, user)`、`err 0x00000004`；拿掉段位址檢查 → `entry point 0x40000000 is not in an executable segment`。新配的頁不清 0 的實驗看不出差別（頁框剛好是 0），沒放進章裡。


## Step 18（2026-12-20，替身工具鏈）

- payload 40684 bytes（替身），比 Step 17 多 4016 bytes（自審前 39628）。CR0.WP 是 bit 16（0x00010000）；開分頁之後設、讀回來是 1。
- 開機測試：kernel 寫唯讀的 0x40000000 → error code 3（present + write + kernel）；`copy_to_user` 唯讀頁 -14、可寫頁 0；`copy_from_user(0x00100000)` -14；`copy_to_user(0x40001FFE, 4)` -14；`write(1, 0x40001FFC, 8)` 印 abcd、回 4（自審前：印空字串、回 -14）；`write(1, 0x00100000, 0)` -14（自審前 0）。`mem` 仍是 32468 個空頁框。
- 實驗：不開 WP → `CR0.WP = 0`、kernel 的寫入沒有 #PF；loader 一開始就映射成唯讀 → eip 0xF9F0（`elf_load` 清 0 迴圈的 `movl $0x0,(%eax)`）、eax = 0x40000000；`copy_to_user` 不查 W → eip 0xFE05（`copy_to_user` 的 `mov %bl,-0x1(%eax)`）、eax 0x40000001、ebx 低 8 位 0x18。

## Step 19（2026-12-20，替身工具鏈）

- payload 42336 bytes（替身），比 Step 18 多 1652 bytes。FILES.ELF 6480 bytes，cluster 138 起（13 個）；fs.img 仍是 256 個磁區。
- pid：hello 7、COUNTER 8 與 9、FILES 10、shell 的 run hello 11。FILES.ELF 的結果：fd 3；16 次 read、1600 bytes、第 17 次 0；-2、-36、-14、-9；readme 是 4、讀進 text -14；5 6 7 然後 -24；close 0 然後 -9；再開拿到 3；write(2) 回 39；read(3, kernel, 0) -14。`mem` 仍是 32468、heap 16272。
- 實驗：結束時不關檔 → `heap is NOT as before`；close 不清表格 → 第二次 close 回 0、heap 印 `double free of 0xe0001090`，open 回 -24，`read(3, kernel, 0)` 回 -14（用到已釋放的物件），結束時 task_exit 與 reap 各再釋放一次（4–7 已合併、`is not a heap block`）；sys_open 直接用使用者指標 → 太長的名字與 kernel 位址都回 -2。

## Step 20（2026-12-20，替身工具鏈）

- payload 43924 bytes（替身），比 Step 19 多 1588 bytes。fs.img 多 SPAWN.ELF、ECHOLINE.ELF，`ls` 列出 10 個檔案。
- pid：hello 7、COUNTER 8 與 9、FILES 10、SPAWN 11（子行程 12、13、14、15，BAD.ELF 被拒、不佔 pid）、shell 的 run hello 16。開機測試 182 行期望；本地用 `-t 55`，CI 的 timeout 改成 60 秒。
- 實驗：`process_wait` 拿掉 `parent == me` → SPAWN 卡在 wait(自己)，最後一行是 `spawn("BAD.ELF") = -8`；開機測試不呼叫 `process_reap_orphans` → `orphan 15 is still in the process table (leaked)`、`5 missing`；`read_console` 拿掉 `sti; hlt; cli` → `run echoline` 之後整台機器停住。
- 兩個讀者同時搶鍵盤在 QEMU 測不出來（只修、沒有測試），章裡用圖說明。

## Step 21（2026-12-20，替身工具鏈）

- payload 42416 bytes（替身），比 Step 20 少 1508 bytes。SHELL.ELF 12236 bytes（text 0x1b30 左右、2 頁）；ls 列出 11 個檔案、55583 bytes。
- pid：SHELL.ELF 16、run hello 17、run echoline 18、exit 之後的新 shell 19。開機測試 194 行期望；本地用 `-t 70`。
- mem：32462 free frames（比 Step 20 少 6 頁：shell 的 pd、pt、text 2 頁、data、堆疊）；heap 4 頁、3 塊、12144 bytes（shell 的 PCB 96+16、kernel 堆疊 4096+16）。
- sleep 測試：`read(0)` 原本把緩衝區現有的都拿走時，丟掉的 scancode 在 0、1 之間跳（Enter 的放開碼有時被讀走）；拿到 Enter 就停之後連跑三次都是 1。
- 實驗：init 不重啟 → exit 後沒有回應；readdir 抄 `struct fat_file` → `S.TXT 1163153230`、`LINE.ELF1330135877`、總數 724579112；行緩衝區放 `.rodata.line` → `#PF at 0x40001c60 (protection, write, user)`、每秒重啟一次。

## Step 22（2026-12-20，替身工具鏈）

- payload 45068 bytes（替身），比 Step 21 多 2652 bytes。os.img 386 個磁區（197632 bytes）：LBA 0 Stage 1、1–128 kernel、129–384 FAT12、385 寫入測試。
- QEMU 的 IDENTIFY：型號 "QEMU HARDDISK"、word 60–61 = 386。開機測試 198 行期望。mem 與 Step 21 相同（32462）。
- 實驗：不等 DRQ → `read LBA 129: boot sector signature 00 00`、FAT 掛載成功但根目錄亂碼；disk_read 不加 FS_LBA → `fat: only 512-byte sectors`。少等 400 ns、不等 BSY、少了 flush 在 QEMU 都測不出來。
- `scripts/disk-check.py` 通過後把 LBA 385 清回 0（同一個映像再檢查要 kernel 再寫一次）。

## Step 23（2026-12-20，替身工具鏈）

- payload 51108 bytes（替身）。SHELL.ELF 13264 bytes，text 0x203c 超過 2 頁（mem 的頁框數因此不比對）；WFILE.ELF 5884 bytes。
- pid：WFILE 16、SHELL 17、run hello 18、run echoline 19、exit 後的新 shell 20。開機測試 228 行、重開機 8 行；本地 `-t 100`。
- 刪掉 BIG.TXT 之後空 cluster 121（替身；依 ELF 大小而不同）。ls 13 個檔案、62506 bytes。
- 實驗：noopencheck（不更新、不檢查開著）→ abcde、unlink 0、creat 6、leaked；onefat → DIFFER（讀回仍然一樣）。寫 12 位元項目蓋掉隔壁：開機測試照過，兩個檔案輪流變長才會壞（2026-12-27 實測）。


## Step 24（2026-12-22，替身工具鏈）

- payload 55800 bytes（替身），比 Step 23 多 4692 bytes，上限 65536。CAT.ELF 5120、WC.ELF 5628、ARGS.ELF 6320、HEAP.ELF 7964 bytes；`ls` 16 個檔案（第一次開機寫了 KEEP.TXT 之後 17 個）。
- pid：ARGS 17（子行程 18–21）、HEAP 22 與 24（子行程 23、25）、SHELL 26、run hello 27、exit 後的新 shell 35。開機測試 272 行、重開機 8 行；鍵盤腳本約 70 秒，本地 `-t 72` 以上，CI 用 110。
- PCB 100 bytes，kmalloc 湊成 112：mem 的 heap 是 12128 bytes（Step 23 是 12144）。
- `args one`：esp 0x403fffe0、argv[0] 0x403ffff7、argv[1] 0x403ffffc。HEAP.ELF 的 heap 起點 0x40002000（text、.bss 各一頁）。
- 實驗：kptr → `#PF at 0xe0000041 (protection, read, user)`；lowzone → spawn 回 -12；nozero → 第二次 WRONG；失敗不還頁 → 5 個空頁框變 0 個。程式段放在 0x403FE000 的 ELF：改之前收、改之後 `outside user space`。

## Step 25（2026-12-22，替身工具鏈）

- payload 62500 bytes（替身），比 Step 24 多 6700 bytes（大半是測試的程式與字串），上限 65536。
- `sleep(500)`：換進來 2 次；換回空轉是 1583222 次（另一次 1630112），等 0.1 秒的子行程 202939 次。
- mutex 的 `while` 改成 `if`：200 次加法剩 101。`sem_down` 檢查完讓出再睡：卡在生產者與消費者的測試。
- PMM 不關中斷：在 `pmm_alloc_frame` 的 22 條指令之後插隊會拿到同一頁（條數依編譯器而不同）。
- PCB 120 bytes，kmalloc 湊成 128；開機測試同時有 3 個 kernel 堆疊，heap 長到 5 頁：mem 是 16208 bytes。
- pid：測試用到 38，SHELL 39，run hello 40，第二個 shell 48。

## Step 26（2026-12-22，替身工具鏈）

- payload 67.5 KB（替身），上限 98304（192 個磁區）。FORK.ELF 8792 bytes；`ls` 17 個檔案（有 KEEP.TXT 時 18 個）。FS_LBA 193、SCRATCH_LBA 449、os.img 450 個磁區。
- pid：FORK 39（子行程 40–52）、SHELL 53、run hello 54、第二個 shell 62。開機測試 308 行。
- heap：多一張 32736 bytes 的表，17 頁、4 塊、32592 bytes 空著。
- 不清 TLB 的實驗要「不換 CR3、直接寫」才看得到；FORK.ELF 自己測不出來。

## Step 27（2026-12-22，替身工具鏈）

- payload 約 69.5 KB（替身），上限 98304。SHELL.ELF 16132 bytes、PIPE.ELF 8780 bytes；`ls` 18 個檔案（有 KEEP.TXT 時 19 個）。
- pid：PIPE 53（子行程 54、55）、SHELL 56、run hello 59、第二個 shell 89。開機測試 344 行，CI 給 145 秒。
- 期望檔裡 `vibeOS> vibeOS> exit`：裡面的 shell 印了提示字元才讀到檔尾。
- pipe 緩衝區 512 bytes；`notes.txt` 1600 bytes，一定會睡。

## Step 28（2026-12-22，替身工具鏈）

- payload 72.2 KB（替身），上限 98304。使用者程式連結加 `-n`：HELLO.ELF 5192 → 1224 bytes，SHELL.ELF 14208 bytes；`ls` 20 個檔案（有 KEEP.TXT 時 21 個）。
- pid：SIGNAL 56（子行程 57–68）、SHELL 69、run hello 72、第二個 shell 102。開機測試 360 行；`tests/signal.*` 33 行，約 26 秒，跑完自己 `quit`。
- heap：PCB 變大，32512 bytes 空著（17 頁、4 塊不變）。
- 不叫醒的實驗要用 `sleep` 看：讀鍵盤的會被「放開 C」的 scancode 叫醒。
- `putd` 把數字排在堆疊上再 write；在 ring 0 印不出來（esp 是 kernel 的），所以 SIGNAL.ELF 的假框架測試只印現成的字串。

## 2026-12-27：做教學影片時重查的結果

全書逐章重讀，把標「推論」的說法盡量實測（真的 i686-elf-gcc 15.2.0、QEMU 8.2.2）。
- 逐條的原句、更正與根據：`step_videos/errata.md`；實驗指令與輸出：`step_videos/stepNN/exp/run.sh`、`run.out`。
- 推翻的說法收進 `docs/_build/claims.py`，`check.py` 會擋，免得改稿時又寫回去。
- **Step 28 之後修掉的 kernel 洞**（分支 `fix-ring3-debug-trap`；測試在 `user/signal.c` 的 `step`、`step_syscall`）：ring 3 用 `popfl` 開 TF → #DB → 整台停機（`kernel/isr.c` 第 110 行，n == 1 不算程式的錯；Step 14 起一直都在）。修法：1 號例外不再排除，來自 ring 3 就只結束那個程式。QEMU 8.2.2 把 `int1`（0xF1）當成 #UD，那條指令測不到 #DB。
- 建議補進開機測試的兩項（目前抓不到）：兩個檔案輪流變長（FAT12 項目蓋掉隔壁）；fork 之後兩邊都 close 時有沒有 `kfree: double free` 警告。

## Step 29（2026-12-30，替身工具鏈、QEMU 8.2.2）

- 匯流排 0 有六個功能：00:00.0 8086:1237、00:01.0 8086:7000、00:01.1 8086:7010、00:01.3 8086:7113（IRQ 9）、00:02.0 1234:1111、00:03.0 8086:100e（IRQ 11）。
- 網卡 BAR0 0xfeb80000（旗標 0、128 KB）、BAR1 0xc001（I/O 0xc000–0xc03f）；顯示卡 BAR0 0xfd000008；網卡的命令／狀態 0x00000103（bus master 沒開）。
- payload 74440 bytes，上限 98304。開機測試 375 行期望。pid 不變（SHELL 71）。

## Step 30（2026-12-30，替身工具鏈、QEMU 8.2.2、libslirp 4.7.0）

- payload 78536 bytes，上限 98304。網卡用 22 個頁框（1 張 page table、1 個放環、20 個放緩衝區）。開機測試 382 行期望；pid：receiver 71、SHELL 72、run hello 75、第二個 shell 105。沒有網卡時 SHELL 是 71。
- 寫 RCTL 之後第一個回覆 980–990 ms；之後 100 次來回 480–500 ms（測試每 10 ms 看一次）。
- 環滿時 QEMU 先排隊、不丟；推 tail 時把排著的全部拿來試，放不下的丟掉、MPC 加一。送 60 個都不收：環裡 31、排隊 29；一格一格還 → 收 32、丟 28；整批還 → 收 60。
- 10.0.2.2 的 MAC 是 52:55:0a:00:02:02；ARP 回覆 64 bytes（不含 CRC）。

## Step 31（2026-12-30，替身工具鏈、QEMU 8.2.2、libslirp 4.7.0）

- payload 84776 bytes，上限 98304。開機測試 395 行期望；pid：receiver 71、napper 72、netd 73、askers 74 與 75、SHELL 76、run hello 79、第二個 shell 109；沒有網卡時 SHELL 72。`mem`：17 頁、6 塊、28144 bytes 空。
- 10.0.2.2 = 52:55:0a:00:02:02、10.0.2.3 = 52:55:0a:00:02:03；10.0.2.99 沒有人回答。線上 210 個封包（202 個是 Step 30 的）。
- 問完到睡著之間開一下中斷：0 ms → 1000 ms，每次都發生。
- 沒有 packed：arp_pkt 32 bytes，封包 46 bytes；第二處補的空格帶出堆疊上的 `01 00`。
- 沒還原的 ASKING 格子：下一個人還是會問（ask_again 早就過了），但會一直收沒人問過的回答。讀 code 得到的，沒有實測。

## Step 32（2026-12-30，替身工具鏈、QEMU 8.2.2、libslirp 4.7.0）

- payload 91176 bytes，上限 98304。開機測試 417 行期望，ping 另外 39 行；pid：SOCK.ELF 76、SHELL 82、run hello 85、第二個 shell 115；沒有網卡時 SHELL 72。`mem` 和 Step 31 一樣：17 頁、6 塊、28144 bytes 空。
- 10.0.2.2 與 .3 回 ping 時 TTL 是 255；回應原封不動，1472 bytes 的內容也回得來。
- 192.0.2.1：送得到閘道；這台測試機上有收到回應，別的機器不一定，所以測試不看。
- 短封包後面補的 0 不影響檢查和：長度錯了檢查和抓不到。
- `connect(fd, ip, 80)` 曾讓 ping 的 socket 什麼都收不到（記了 port，收到的永遠是 0）：審查時發現，已修，SOCK.ELF 有測。

## Step 33（2026-12-30，替身工具鏈、QEMU 8.2.2、libslirp 4.7.0）

- payload 93544 bytes，上限 98304（剩 4760）。開機測試 424 行期望，查名字另外 51 行；pid 和 Step 32 一樣（SOCK.ELF 76、SHELL 82、run hello 85、第二個 shell 115）。
- 開機後 UDP 的本機 port 從 49152 起：49152 是 udp_selftest，49153–49155 是 SOCK.ELF。
- libslirp 會檢查 UDP 檢查和：漏了假的標頭，封包到不了主機。
- kernel heap 長大不會縮，長到幾頁要看當時同時有幾個行程：同一份測試在這台機器是 19 頁，GitHub 上有一次是 18 頁（期望檔寫死 19 頁，main 紅了一次；PR 上那次剛好也是 19）。不變的是「空頁框＋heap 頁」32442 與「heap 用掉」41488 bytes，mem-check.py 比這兩個。
- 10.0.2.3:53 有把問題轉給主機的 DNS、也有回答回來（這台機器查外面的名字一律「沒有這個名字」，主機自己查也一樣）。

## 階段八補審（2026-12-30，替身工具鏈、QEMU 8.2.2、libslirp 4.7.0）

- payload 96172 bytes，上限 98304（剩 2132）。開機測試 429 行期望，ping 43 行，pid 沒有變。
- QEMU 的 pc 機型把 e1000 插在 00:1e、前面放 32 個 pci-testdev：表只有 32 格時印 `pci: no e1000 network card`；沒有網卡也是正常的機器，所以只看得到這一行，不會有別的錯誤。
- BAR0 寫成 0 再呼叫 e1000_init：以前照樣映射實體位址 0，重置等不到才放棄，bus master 還開著。
- 每次都慢 1.2 秒的 ping：以前印 4 sent, 2 answered（不是 0：等的 1 秒從收到遲到的那一個重新算起），現在 1 秒從送出去算起、遲到的也算，3 answered（最後一個沒有人等）。
- ARP 表塞滿 6 格問了沒有人答的，再問一個新的位址：只看「最久沒用」的話，被趕走的是閘道。
- 在 shell 輸出之前把 QEMU 暫停 4–6 秒（模擬主機很忙）：舊的 boot.keys 與 reboot.keys 都會紅，改用 waitfor 的會過。

## Step 34（2026-12-30，替身工具鏈、QEMU 8.2.2）

- payload 98764 bytes（合併 commit 44be935，含 #90；自己的分支是 96168），上限 131072（`KERNEL_SECTORS` 256）。os.img 514 個磁區，檔案系統在 LBA 257，測試用的磁區 LBA 513。
- 開機測試 449 行期望（合併 #90 之前）；pid：VM.ELF 82（子行程 83–86）、SHELL 87、run hello 90、第二個 shell 120；沒有網卡時 VM 72、SHELL 77。
- `mem`：17 頁、7 塊、28000 bytes 空（shell 多一塊 `struct vm` 124 → 128 加標頭 16）；shell 答應了沒配 15 頁（堆疊 16 頁用了 1 頁）。
- Ubuntu gcc 13 預設 `-fstack-clash-protection`：大陣列會每頁先 `orl $0,(%esp)`；替身工具鏈已關掉。
- 堆疊 0x403F0000–0x40400000，heap 上限 0x403E0000；80000 bytes 的陣列最低落在 0x403ec6f0，無底遞迴停在 0x403eff98。

## Step 35（2026-12-30，替身工具鏈、QEMU 8.2.2）

- payload 100832 bytes，上限 131072。開機測試 473 行期望；pid：MMAP.ELF 87（子行程 88–101）、SHELL 102、run hello 105、第二個 shell 135；沒有網卡時 SHELL 92。
- `mem`：18 頁、8 塊、31632 bytes 空（`struct vm` 512、SHELL.ELF 的開檔物件 64，各加標頭 16；FORK.ELF 同時 8 個行程時 heap 多長一頁）。
- 磁區（扣掉找檔案的）：HELLO.ELF 3 讀 2、SHELL.ELF 29 讀 20、MMAP.ELF 34 讀 9；最後的符號表不屬於任何一段，不會讀到。
- 找一個檔案本身要讀 30 個左右的磁區：`fat_open` 每一項都從根目錄的頭走起，而目錄只快取一個磁區。
- mem-check.py 比的是「空頁框－答應了的＋heap 頁」：shell 的 text 跑到才讀，空頁框會少，答應了的同時少一樣多。
- 128 MB 的機器把記憶體全部 `mmap` 走，要 32 張 page table，剛好等於 kernel 留的 32 個頁框，看不到 page table 沒算進去的錯；256 MB 的看得到。

## Step 36（2026-12-30，替身工具鏈、QEMU 8.2.2）

- payload 105408 bytes，上限 131072。os.img 2360320 bytes（4610 個磁區）：swap 區 LBA 513–4608（4096 個磁區、512 格），測試用的磁區 LBA 4609。
- 開機測試 478 行期望；128 MB 的機器 pid 沒有變（SWAP.ELF 只在 16 MB 以下的機器上跑），一頁都沒搬。`mem` 第二行：0 of 512 pages used, 0 out, 0 in, 0 text pages dropped。
- 8 MB 的機器（沒有網卡）：pmm 1760 個空頁框；SWAP.ELF 跑完之後 `mem` 印 26905 out、23703 in、12 text pages dropped（數字會跟著時間差變）；整個開機測試約 25 秒。
- 60 頁一直在用、另外 1936 頁繞五圈：看 A 位元讀回來 60 頁，不看 300 頁。
- 5 個 `fork` 出來的小行程，每個要 5 個頁框（page directory、page table、堆疊）；一次騰一頁的話，第 5 個就 -12。
- swap 滿了、頁框 0 個的時候讀不回任何一頁：`PMM_FLOOR` 8 個不給 kernel。
- 檔案系統 249 個 cluster：真的工具鏈（CI）做出來的程式比替身大，SWAP.ELF 14660 bytes 時剩 16 個，MMAP.ELF 寫 9000 bytes（18 個）回 -28；改小之後剩 24 個。

## Step 37（2026-12-30，替身工具鏈、QEMU 8.2.2）

- payload 106884 bytes，上限 131072。檔案系統 512 個磁區（256 KB），LBA 257 起：FAT 兩個磁區、資料區從磁區 9 起、503 個 cluster；swap 區 LBA 769，測試用的磁區 LBA 4865，os.img 4866 個磁區。
- FAT12 第 341 項跨在兩個磁區上（byte 511 的後半與 byte 512）。
- 開機之後空 271 個 cluster（28 個檔案）；`cat a>>a` 讀到 0 才停的話，2 bytes 變成 138752 bytes 才因為滿了停下來。
- 讓第 n 次 disk_read 失敗（`disk_fail_read`）：打開目錄第二個磁區裡的檔案，每一項都從頭找起，要失敗好幾十次才會走到 `fat_create`。
- 開機測試 481 行期望；pid 沒有變（APPEND.ELF 只在 shell 裡跑）。

## Step 38（2026-12-30，替身工具鏈、QEMU 8.2.2）

- payload 111980 bytes，上限 131072。根目錄 29 個檔案加 DOCS；`fs/DOCS` 在 cluster 37、PATHS.TXT 44、DEEP 51、裡面的 NOTES.TXT 58；開機之後空 244 個 cluster。
- 打開 `/docs/deep/notes.txt` 讀 3 個磁區。`mkdir` 寫 4 個磁區：新目錄、兩份 FAT、上一層。
- 慢硬碟的測試（一秒寫 2 次）只有 25 秒：fatw_selftest 裡每多一次 `mkdir` 加 `rmdir` 就是 3.5 秒，不要用迴圈試。
- struct file 又多 16 bytes（串起來的指標、哪個目錄、屬性），shell 起來之後 heap 空 31616。
- `spawn` 不給 argv 時，argv[0] 就是給的路徑：`[/ARGS.ELF]`。

## Step 39（2026-12-30，替身工具鏈、QEMU 8.2.2）

- payload 116652 bytes，上限 131072。檔案系統 528 個磁區（264 KB）：日誌在磁區 1–16，FAT 17–20，根目錄 21–24，資料區從 25 起；swap 區 LBA 785，測試用的磁區 LBA 4881，os.img 4882 個磁區、2499584 bytes。
- `CRASH.ELF`：28 批、每批 1 到 5 個磁區、186 次寫入、57 次 flush（沒有日誌時 65 次與 65 次）。`scripts/crash-test.py` 4 核約 1 分鐘，真的開機 375 次左右，每次不到 1 秒（檔案系統很早就掛）。
- QEMU 的 ATA 是 PIO：一個命令寫好幾個磁區，`blklogwrites` 記成好幾次，一次一個磁區。限速 `iops-write` 也是一個磁區算一次。
- 慢硬碟的測試（一秒寫 2 次）現在要 52 秒左右，用 `tests/slow-disk.keys` 看到結果就關掉。
- `blklogwrites` 的檔案：第一個磁區是標頭；每一筆一個磁區的描述（磁區號、幾個、旗標、長度，都是 u64；旗標 bit 0 = flush），後面接資料。

## Step 40（2026-12-31，替身工具鏈、QEMU 8.2.2）

- payload 120336 bytes，上限 131072（真的工具鏈在 Step 39 是 118092，比替身多約 1.4 KB）。
- QEMU `-smp 2`：MP table 只列 APIC ID 0；`-smp 2,sockets=2` 列 0、1。ACPI 的 MADT 都列兩顆。RSDP 在 0xF5290，RSDT 在 0x07FE1CAD（128 MB）、0x007E1CAD（8 MB）。`-M pc,acpi=off` 時找不到 RSDP。`-smp 1,maxcpus=4` 時 MADT 有 4 項，enabled 位元只有第一項是 1。
- AP 剛醒來的 CR0：CD、NW 是 1（只設 PE、PG 的話讀回來是 0xE0000011）；BSP 是 0x80010011，SeaBIOS 清掉了 CD、NW。
- 一顆 AP 在有 IDT 之前出例外：triple fault，整台機器重開（QEMU 上兩種都看過：`call` 跳錯、載入同一格 TSS）。
- 沒有送 INIT 直接 STARTUP：沒有反應（SeaBIOS 叫過它，它停在 hlt，不是在等 STARTUP）。

## Step 41（2026-12-31，替身工具鏈、QEMU 8.2.2）

- payload 124400 bytes，上限 131072。根目錄 31 個檔案（多了 CALLS.ELF）。
- 兩顆各加一百萬次、只關中斷：兩百萬次裡看過 1697802 到 2000000，每次不同。四顆：看過 2635295 / 4000000。
- 用一般的讀寫做鎖（先讀、是 0 才寫 1）：不是每次都壞，跑過 4 次開機壞 3 次。
- 拿掉大鎖，`CALLS.ELF` 兩顆一起跑：看過的 6 次全部錯。
- `-smp 2 -n none` 開到 shell 約 6 秒（4 核的機器）；重複 20 次、一次 2 個，約 64 秒。
- `sbrk` 不能縮小（負的當成很大的正數，回 -ENOMEM），要還記憶體用 `munmap`。
- `irq_save()` 在 kernel（不算 kernel.c 的測試）有 71 處。

## Step 42（2026-12-31，替身工具鏈、QEMU 8.2.2）

- payload 127664 bytes，上限 131072（真的工具鏈約再多 1.4 KB）。根目錄 32 個檔案（多了 TWO.ELF）。
- `two`：一份接一份 54 個 tick、兩份同時 27 個；一顆 CPU 時 54 對 54。主機上同時開 18 台 QEMU 時會到 60–70 對 60–70：這時測試會紅，不是 kernel 的錯。
- 叫醒閒著的 CPU 20 次：送 IPI 約 1.8 百萬個週期，不送約 536 百萬個（差大約 300 倍）。
- 不停住別顆就搬它的頁：看過的每一次都壞（SWAP.ELF 裡一直寫同一頁的那個行程被 #PF 殺掉）。
- 等鎖時頁被搬走（err_code 過時）：開機兩次 SWAP.ELF 才偶爾撞到一次，所以用排好順序的測試。
- EOI 送給 8259：AP 收到第一個 tick 之後就收不到 VEC_KICK（同一個優先級），`-smp 2` 停在 locks 的第一個測試。
- `-smp 2 -n none` 跑完 tests/smp.keys 約 12 秒；`scripts/smp-suite.sh 2` 一輪約 7 分鐘（ping 與 dns 大多在等時間到）；`-m 8` 的 swap 約 87 秒。

## Step 43（2026-12-31，替身工具鏈、QEMU 8.2.2）

- payload 139900 bytes，上限 163840（`KERNEL_SECTORS` 320）。os.img 4946 個磁區（2532352 bytes）：檔案系統在 LBA 321、swap 區 LBA 849、測試用的磁區 LBA 4945。根目錄 33 個檔案（多了 BUSY.ELF）。
- 兩份一起做、`-smp 2`、主機沒有別的事：memory 41 → 24、heap 30 → 20、fork 26 → 20、pipe 21 → 13、getpid 20 → 18 個 tick。
- 讓別人等最久的（百萬個週期）：memory #PF 726、munmap 113；heap #PF 440、exit 57；fork #PF 261、exit 192、fork 124；pipe read 245、write 219。
- `-smp 1`，Step 42 → 43（tick）：memory 33 → 34、heap 31 → 32、fork 49 → 26、pipe 21 → 21、getpid 33 → 30、talk（2 萬次來回，兩對）69 → 80。用 `-icount shift=2`（時間 = 指令數）：talk 63 → 72、fork（500 次）154 → 60，其他差 2% 以內。
- 取樣找多花在哪裡：monitor 的 `log exec,nochain` 開 0.6 秒，照函式數 TB。
- `-smp 2 -n none` 開到 shell 約 14 秒（多了拆鎖前後的比較），`-smp 4` 約 25 秒。
- swap 那一組（`-m 8 -smp 2`）單獨跑約 105 秒；主機上虛擬 CPU 比核心多一倍時會超過 300 秒。
- 兩顆 CPU 同時對同一個變數做 `++`，各一百萬次，剩 1136043；`lock addl` 是 2000000（tests 的 mmap.c 踩到過）。

## Step 44（2027-01-01，替身工具鏈、QEMU 8.2.2、libslirp 4.7.0）

- payload 145852 bytes（Step 43 是 139900）。根目錄 34 個檔案（多了 TCP.ELF，5.8 KB），空的 cluster 205 個（開機測試寫過檔案之後）。
- libslirp 實測：連到沒人聽的 port，3 ms 內回 RST+ACK（序號 0、確認我們的 SYN）；它說的視窗是 65535；關的時候 ACK 與 FIN+ACK 是兩個封包；沒有得到確認的 FIN 馬上再送一次，之後約 1.1 秒再送。
- 收到 RST 也會回 RST（不屬於任何連線的）：兩邊都回的話 14.6 秒來回 340–360 萬次。
- `hostfwd`：主機的程式 `connect` 一定成功，我們回 RST 之後它讀到檔尾（不是 ECONNRESET）。
- monitor 的 `set_link net0 off`：送出去的封包不見，網卡的描述符照樣做完，所以驅動不會卡住。
- 主機端的程式 `accept` 之後馬上用 SO_LINGER 0 關掉：客機看到的是 -111，不是 -104。

## Step 45（2027-01-01，替身工具鏈、QEMU 8.2.2、libslirp 4.7.0）

- payload 148220 bytes（Step 44 是 145852）。shell 的 pid 105（開機測試多一個 fork）；沒有網卡時 96。
- libslirp 實測：資料一段 1440 bytes（不是 1460），我們的視窗小於一段就停，不填小的空位；停下來之後約 4.7–4.9 秒自己送剩下的空位來問，之後又是一樣；對方（主機的程式）不讀的時候，它的兩層緩衝區合起來收了約 2.9 MB 才說視窗 0，再打開時直接說 65535。
- 我們超過它說的視窗：它每收一個就丟掉、回一個 ACK（視窗 0），不會切斷。
- `write` 一次從程式抄 4096 bytes，所以一次寫 20000 在線上是 1460、1460、1176 重複。

## Step 46（2027-01-01，替身工具鏈、QEMU 8.2.2、libslirp 4.7.0）

- payload 150460 bytes（Step 45 是 148220）。system call 沒有增加。
- QEMU 的接法：`-netdev socket,id=net0,udp=127.0.0.1:A,localaddr=127.0.0.1:B`：送到 A、從 B 收，一個 Ethernet 封包一個 UDP 封包；兩個 `hubport` 用同一個 hubid 就接在一起。`filter-dump` 掛在 net0，錄到的是網卡這一頭（掉了之後）的樣子。
- libslirp 實測：我們的 SYN 重送，它不會再回 SYN+ACK，等自己的計時器（6 秒）；FIN 沒有回音約 1.1 到 1.5 秒再送；跳號的馬上回重複的 ACK；視窗是 0 的時候來的 1 byte 不收、回「還是 0」，打開之後來的 1 byte 收下。
- 連線關完之後，我們遲到的封包會讓它回 RST；我們在 TIME_WAIT，不理。

## Step 47（2027-01-01，替身工具鏈、QEMU 8.2.2、libslirp 4.7.0、主機 Python 的 http.server）

- payload 和 Step 46 一樣（kernel 沒有改）。GET.ELF 8148 bytes。根目錄 35 個檔案。
- Python 的 `http.server` 對 HTTP/1.0 的要求回 `HTTP/1.0 200 OK`，標頭有 Server、Date、Content-type、Content-Length、Last-Modified；404 的說明是 `File not found`，後面跟著一頁 HTML。
- 客機連 10.0.2.2 就是主機的 127.0.0.1，所以網站只綁 127.0.0.1 也連得到。

## Step 48（2027-01-01，替身工具鏈、QEMU 8.2.2、libslirp 4.7.0、主機的 curl）

- payload 152892 bytes（Step 47 是 150460）。system call 多三個：35 bind、36 listen、37 accept。HTTPD.ELF 約 9 KB，根目錄 36 個檔案、2 個目錄，空的 cluster 約 147 個。
- QEMU 的 hostfwd：主機連 127.0.0.1:8080，客機看到的是 10.0.2.2 的同一個 port 號連過來。客機沒有人在聽的時候，主機那邊也會先連上，再馬上被關掉。
- libslirp 在對方先關的時候，FIN 常常和我們的 FIN 在路上交錯，然後把它自己的 FIN 再送一次，上面帶著新的確認。
- 客機送 RST 之前送出去的資料，libslirp 已經交給主機的程式了，所以「沒讀完就關」在這裡看不出後果；真的網路上，對方可能會丟掉。

## Step 49（2027-01-02，替身工具鏈、QEMU 8.2.2）

- payload 156348 bytes（Step 48 是 152892）。system call 多四個：38 thread_create、39 thread_exit、40 thread_join、41 gettid。根目錄 37 個檔案。shell 的 pid 是 113。
- 兩條執行緒的區域變數離 20480 bytes：堆疊 16384，空一頁 4096。
- 不拿參考就讀 pipe：另一條關掉讀的那一端之後，寫的人收到 SIGPIPE，行程以 141 結束；讀的人還睡著。
- 等硬碟回來不再看一次：同一頁配兩次；`munmap` 掉的那一段又讀得到，程式讀到 NOTES.TXT 的第一個字元（48）。
- 大鎖 → 小鎖（`-smp 2`，tick）：memory 42 → 24、heap 31 → 21、fork 29 → 22、pipe 22 → 13、getpid 22 → 19；兩個行程 54 → 27。和 Step 48 的 kernel 在同一台機器上量的一樣。

## Step 50（2027-01-02，替身工具鏈、QEMU 8.2.2）

- payload 158620 bytes。system call 沒有多。根目錄 38 個檔案；硬碟空的 cluster 約 100 個。
- 只拿掉「不准同時跑」、別的都不修：RACES.ELF 第一項就 page fault，頁框與承諾的帳壞掉，shell 說沒有記憶體。
- QEMU 的 TCG 也有 TLB：不通知別顆的話，munmap 300 毫秒之後另一條還在寫；fork 之後 20 個子行程有 19 個看得到父行程繼續寫。
- COW 用窗口抄一次，比經過緩衝區抄兩次慢（fork 22 → 25 個 tick）：TCG 的 invlpg 與第一次寫一頁都不便宜。真的 CPU 上沒有量。
- 大鎖 → 小鎖（`-smp 2`，tick）：memory 31 → 21、heap 28 → 19、fork 31 → 22、pipe 21 → 14、getpid 22 → 20。

## Step 51（2027-01-02，替身工具鏈、QEMU 8.2.2）

- payload 159836 bytes，上限 163840，只剩約 4 KB：階段十四一開始就要把 KERNEL_SECTORS 調大。system call 多兩個：42 futex_wait、43 futex_wake。根目錄 40 個檔案。
- PRIMES（200 萬以內 148933 個，4 顆 CPU，主機閒著）：1 條 31 到 32 個 tick、2 條 15 到 16、4 條 8 到 11。每個數字都拿一次鎖的寫法：約 32、32、30。
- 兩條各加一百萬次、共五輪：不加鎖 5 個 tick，剩 100 萬到 124 萬；加鎖 130 到 150 個 tick，都是 200 萬。
- QEMU 的 TCG 沒有快取：兩顆 CPU 用原子指令搶同一個變數不會變慢，false sharing 也量不出來。
- 條件變數用 if 不用 while：兩個消費者、五萬個，有兩三千次醒來時佇列是空的。
- CI 的 boot job 到 Step 50 是 48 分鐘，上限 60；最久的是兩顆 CPU 重跑全部（16 分鐘）。再加測試之前要先拆開，或把上限調高。

## Step 52（2027-01-02，替身工具鏈、QEMU 8.2.2）

- payload 162652 bytes，上限 229376（`KERNEL_SECTORS` 448）。os.img 5570 個磁區（2785 KB）：檔案系統在 LBA 449、swap 區 LBA 1473、測試用的磁區 LBA 5569。997 個 cluster，空的約 560 個。根目錄 41 個檔案。
- 顯示卡 1234:1111，BAR0 `0xfd000000`，16 MB；VBE ID 讀到 0xB0C5。1024×768×32 時一列剛好 4096 bytes。
- QEMU 打開 VBE 時會改 VGA 的暫存器（GFX 第 6 個、CRTC 幾個），關掉時不改回來。只還原字型不還原暫存器，screendump 的大小是 1024×768；忘了先關 CRTC 的寫入保護是 1152×656。
- 文字模式的 screendump 是 720×400：一格 9×16，第 9 個點是空的。游標會閃，比對時略過最下面兩列。

## Step 53（2027-01-02，替身工具鏈、QEMU 8.2.2）

- payload 170908 bytes。根目錄 42 個檔案（多了 PAINT.ELF）。
- QEMU 的滑鼠：一個封包最多 ±127，一次移動拆成好幾個送；它的佇列只排得下 16 個 byte，放不下的留到「下一次動」才送。所以測試一次最多動 500。`mouse_button` 的值是 1 左、2 中、4 右。
- 往右 5 是 `08 05 00`，往下 5 是 `28 00 FB`，往左 2 往上 1 是 `18 FE 01`，按下左鍵是 `09 00 00`，往右 300 是 `7F`、`7F`、`2E` 三個封包。
- 8042 的命令 0xD2、0xD3 可以假裝鍵盤、滑鼠送來一個 byte，QEMU 支援。`-M pc,i8042=off` 是沒有這顆晶片的機器，port 0x64 讀到 0xFF。

## Step 54（2027-01-02，替身工具鏈、QEMU 8.2.2）

- payload 171132 bytes。根目錄 43 個檔案（多了 DESK.ELF）。
- 桌面開著三個 300×200 的視窗：3 MB 的 back，每個視窗 240 KB。F5 檢查時再借 3 MB，用完就還。
- 一開始畫整張 786432 個像素；302×221 的視窗往右 10 點：併成一塊 68952，分開畫 133676。

## Step 55（2027-01-02，替身工具鏈、QEMU 8.2.2）

- payload 174248 bytes。根目錄 46 個檔案（多了 CLOCK、WINTEST、POLL 三個 .ELF）。
- 一個視窗 200×160 的像素 128 KB，加上 4 KB 的字型，共用記憶體 33 頁；桌面自己再抄一份。
- 行程表 24 格之後：開機時 fork 塞滿是 23 個子行程，shell 的 pid 從 104 變成 120。
- 拿掉「睡之前再看一次號碼」：64 格的清單、`-smp 4`，不到 30 次就漏掉 5 次。

## Step 56（2027-01-02，替身工具鏈、QEMU 8.2.2）

- payload 176584 bytes。根目錄 48 個檔案（多了 TERM、PTYTEST 兩個 .ELF）。
- 一個 pty 2.4 KB 左右，在 kernel heap。終端機的視窗 640×400，像素 1000 KB。
- 在終端機打 `help`：桌面疊 30 次、抄 1056000 個像素；改成每個字都畫是 750 次左右、8439040 個。

## Step 57（2027-01-03，替身工具鏈、QEMU 8.2.2）

- payload 179144 bytes。根目錄 49 個檔案（多了 EDIT.ELF，12.8 KB）。system call 多一個：48 rename。
- 打 20 個字送到畫面 2922 bytes（包含一開始的整個畫面）；每次都重畫全部是 34092。
- 存一次 notes.txt 是 6 批、52 次寫入、13 次 flush；前 5 批做完還是舊的。
- QEMU 的 `sendkey ctrl-c-s` 是依序按下 Ctrl、C、S 再一起放開：測「Ctrl 一直按著」用得到。
- QEMU monitor 的 `xp /2000hx 0xb8000` 讀得到文字畫面；游標的位置用 `o /b 0x3d4 14`、`i /b 0x3d5` 讀。

## Step 58（2027-01-03，替身工具鏈、QEMU 8.2.2）

- payload 179144 bytes，和 Step 57 一樣：kernel 沒有改。根目錄 50 個檔案（多了 CC.ELF，15 KB 左右）。
- CC 編的程式：標頭 116 bytes，程式從 0x40000074 開始；字串在 0x40100000。`int main() {return 6*7;}` 的產物 168 bytes。
- `int f(int a, int b) { return a - b * 2; }`：CC 18 個指令（不算走不到的結尾），gcc -O2 是 5 個。
- 在 QEMU（TCG）裡編 20 個小程式一共 310 到 370 ms。
- CC 吐的機器碼可以直接在 x86 Linux 上跑：要把 exit、write 的號碼換掉，並且把每一段在檔案裡對齊 4096（Linux 要 offset 與 vaddr 對 4096 同餘；myVibeOS 的載入器不要求）。

## Step 59（2027-01-03，替身工具鏈、QEMU 8.2.2）

- payload 179144 bytes，kernel 沒有改。CC.ELF 31.1 KB；根目錄 51 個檔案、3 個目錄（多了 LIB.C 與 /SRC）；開機後空的 cluster 約 350 個。
- CC 編的程式四段：程式 0x40000000、字串 0x40100000、有初始值的 0x40180000、沒有初始值的 0x40200000；標頭 180 bytes。
- 範例連函式庫編出來 2.8 到 3.9 KB；自己編的 wc 3580 bytes，gcc 的 WC.ELF 2284。
- 484 行、13.7 KB 的原始碼在 QEMU（TCG）裡編 50 到 70 ms；28 個程式一共 0.7 到 1 秒。
- `char` 當作有負號的，和 x86 的 gcc 一樣。
