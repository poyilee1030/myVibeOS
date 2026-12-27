# 做影片時發現的教材錯誤

（「章」欄的原句引自 commit b24e4f1；實驗在各章的 `exp/`。）

## Step 0
- 0.2、章首「誰和誰互動」、圖 0.1、0.8：寫 `i686-elf-gcc` 依序呼叫 cpp、cc1、as。實測（`-###`）只有 cc1 和 as；前處理由 cc1 自己做。【影片 cppe】
- 0.1 表格「連結時自動加入：什麼都不加，除非你要求 -lgcc」：實測不加 `-nostdlib` 時，driver 照樣要 `crt0.o` 和 `-lc`，找不到而失敗。【影片 crte】
- 0.8「下一章」：寫 Step 1 用 i686-elf-as、i686-elf-ld；Step 1–3 的 Makefile 用系統的 as、ld（0.2 自己也這樣寫）。【影片 toole】
- 0.6 說明框：「Step 1 到 Step 7 都是直接呼叫 $(LD)（i686-elf-ld）」，Step 1–3 的 LD 是系統的 ld。
- 0.5：「PATH 裡找不到它們，建置會在半小時後的某一步莫名失敗」，但整支腳本只要 6 分 20 秒；0.7 寫的是幾分鐘到十幾分鐘。
- 章首、0.1 兩處：「約 約 7 分鐘」重複一個「約」。
- 「12 核心的機器」：i5-10400 是 6 核心 12 執行緒。

## Step 1
- 1.9「目前限制」：「扣掉這一章的 47 bytes，剩下的空間連切換到 protected mode 的程式都放不下」。實測開 A20＋GDT＋切換共 86 bytes，放得進 463 bytes（`step01/exp/`）；真正放不下的是之後的 C kernel。【影片 spacee】

## Step 2
- 2.2 面試框：「只剩 510 bytes，放不下切換模式、載入 kernel 的程式」。和 Step 1 的 1.9 同一個說法：Stage 1 現在用 217 bytes，加上切換的 86 bytes 只有 303。真正的理由是 kernel 本身放不下，而且第二段以後可以一直長大。【影片 whye】
- 2.4：「真的軟碟機常需要 AH = 00h 的重置讓馬達轉起來」。重置是讓磁頭回到第 0 軌；馬達來不及轉起來是「要重試」的理由（Ralf Brown's Interrupt List）。【影片 motore】
- 2.4：「（預備 A 的 預備 A 的 A.3 規則表最後一列）」重複。

## Step 3
- 3.6：「ret 彈出了錯的位址」原本標為推論。實際追蹤（`step03/exp/`）證實：`ret` 彈出 0x7C00 的兩個 byte `fa 31`，跳到 0x31FA，亂跑到 0x6792 才 #GP。可以把「沒有逐條追蹤」改成追蹤結果。【影片 stray】
- 章首「這一章不講」：「ring 3、TSS 這些特權層級的東西這本書目前用不到」已過期，Step 14 就用到了；3.5 面試框「之後要支援 user mode 還得加…」可以指到 Step 14。【影片 flat 口頭帶過】
- 3.4：「正是 預備 A 預備 A 的 A.1 的那個陷阱」重複。

## Step 1（補）
- 1.1：serial 少字的原因原本沒有給出處；SeaBIOS rel-1.16.3 `sercon.c` 有輸出緩衝，由計時器中斷（`clock.c` → `sercon_check_event()`）送出。可以補上依據（圖 1.1 也寫了「從兩次實跑的差別推得，沒讀 SeaBIOS 原始碼」）。

## Step 4
- 4.6 ⑧：「3 個參數 12 bytes，加上前面為了對齊多減的 12 bytes，共 0x10」。12＋12 是 24（0x18）；`add $0x10` 只加回 16，剩下 8 由下一條 `leave` 一起還原。【影片 adde】
- 4.4：「/DISCARD/ …不丟掉的話 objcopy -O binary 會把它們也放進映像」。實測拿掉 `/DISCARD/`，stage2.bin 一樣是 408 bytes；`.comment` 沒有 ALLOC 屬性，objcopy -O binary 本來就不放；kernel.o 也沒有 `.eh_frame`。【影片 disce】
- 4.8：「-std=gnu99 是 C99 加 GNU 擴充，inline asm 要用」。repo 寫的是 `__asm__`，`-std=c99` 也編得過；只有寫成 `asm` 才需要 gnu99。【影片 mk 口頭帶過】
- 4.5、圖 4.6：「SeaBIOS 清低位記憶體」標為「從結果推得」，現在有出處（`post.c` 的 `startBoot()`，清 0x7000–0x8FFFF）。

## Step 5
- 5.6 面試框、5.9「outb 少了 volatile」、圖 5.7：說 `outb` 沒有輸出、少了 volatile 會被刪掉。相反：GCC 文件「asm statements that have no output operands … are implicitly volatile」，實測拿掉 `outb` 的 volatile，`out` 一條都沒少；真正需要的是有輸出的 `inb`，拿掉後 `while ((inb(LSR) & 0x20) == 0)` 被編成讀一次、`jmp` 自己的死迴圈（`step05/exp/`）。【影片 vole、volrun】
- 圖 5.5：「kernel 印了 47 列：前 22 列被擠掉了」應為 23 列（banner 2 列＋line 1–21）；章首「畫面只留最後 25 列」也沒算游標所在的空白列（5.1 節的說明是對的：47＋1＝48 列）。【影片 counte】
- Step 4 的 4.7／圖 4.8 若有「outb 要 volatile 才不會被刪」的同樣說法一併改（圖 4.8：「volatile：有副作用，不能刪、不能合併」對 outb 而言是自動的）。

## Step 6
- 6.6、圖 6.9、測驗 4：說 `ret` 代替 `iret` 沒出事，是因為 `kernel_main` 結尾的 `leave` 還原了 ESP。實測 `leave`（0x7FDC）一次都沒執行到：第二個實驗的 fault handler 就停機了。沒出事是因為之後的程式不靠 ESP 的絕對值，而且永遠沒有返回。【影片 rete】
- 6.6 ③：「和正確版本的輸出一模一樣」。實測暫存器 dump 的 `esp` 是 0x0008FFD8，正確版本是 0x0008FFE0，剛好少 8（指令的 grep 沒把那一行印出來）。【影片 rete、retrun】
- 6.8「gate 結構沒有 packed：第一個例外就 triple fault」：`struct idt_entry` 的欄位（2,2,1,1,2）本來就沒有 padding，實測拿掉它的 packed 一切正常；會出事的是 `struct idt_ptr`（2＋4，中間補 2 bytes）。6.3 本文是對的。【影片 packe】
- 6.4、圖 6.5「Intel 規定 8、10–14、17 號會多推」：開了 CET 的 CPU，21 號（#CP）也有（repo 的註解有寫）。

## Step 7
- 7.9「除數的低高 byte 寫反：…例如快了幾百倍」：11931 = 0x2E9B 寫反是 0x9B2E = 39726，除數變大，是變慢：30.04 Hz，約慢 3.3 倍。實測 9 秒只印到 tick=200（`step07/exp/`）。【影片 swape】
- 7.6、圖 7.8、測驗 4、7.9「共用變數沒有 volatile」：說改成 inline／LTO 就會卡住（圖上註明沒有實跑）。實測把 pit.c 併進 kernel.c、拿掉 volatile，照樣 PASS：主迴圈的 `__asm__ volatile ("hlt")` 是 basic asm，GCC 15.2 把它當成可能改到記憶體，每圈重讀。再把它改成 extended asm（`("hlt" : : )`）才真的卡住，迴圈編成 `hlt; jmp`。結論（要加 volatile）不變，理由要補：現在有兩層巧合。【影片 volx、volrun】

## Step 8
- 8.11「映像也只剩 555 bytes 的空間」：8192 − 7797 = 395，8.1 ② 寫的 395 才對。【影片 lefte】
- 8.7「Caps Lock 長按…照鍵盤規格推論的，沒有在 QEMU 裡重現過」：用 QMP 的 `input-send-event` 連送 4 次按下，重現了（`step08/exp/`）：repo 的寫法印 `A`，拿掉 `capslock_down` 印 `a`。可以把推論改成實測。【影片 capsrun】

## Step 9
- 9.9「64-bit 的除法…寫了 / 4096 就會連結失敗」：實測不會。4096 是 2 的次方，gcc 直接編成位移，沒有 `__udivdi3`；除以變數才會連結失敗（`step09/exp/`）。同一段的「這一句是推論」可以改成實測結果。pmm.c 註解的「64-bit 除法要呼叫 __udivdi3」指一般除法，不算錯。【影片 dive、divrun】
- 9.5 ③「acpi = 1（有效）」：這個 1 不是 BIOS 回的，是 stage2 第 79 行預先填的。SeaBIOS 1.16.3 `src/system.c` 的 `handle_15e820` 只寫 20 bytes（`sizeof(e820_list[0])`）；預先填 5，記憶體裡就是 5；填 0，空頁框變成 0 個。值得補一句。【影片 acpi】
- 9.12「EBX…不一定是索引（推論）」：可補 SeaBIOS 出處：它剛好就是索引（`e820_list[regs->bx]`、`regs->ebx++`），規格沒有保證。
- 9.12「先把 bitmap 清成 0…配到 VGA」：在這個 kernel 裡，第一個 1 MB 另有規則 1 擋著，QEMU 的洞又都在 bitmap 管的範圍之外或 1 MB 以下，所以不會真的發生；屬於一般性的提醒，可以註明。
- 9.9 實驗 ③「配頁和還頁問的是同一個函式」、面試框「配頁和還頁都問它」：pmm_alloc_frame 不呼叫 frame_allocatable；問它的是 pmm_init（建表）和 pmm_free_frame（還頁）。9.9 後段「初始化與還頁都呼叫」才對。

## Step 10
- 圖 10.7（f7）「0x00B000 PMM 的 bitmap」：Step 10 的 kernel 變大，`__kernel_end` 是 0xB89C，bitmap 在 0xC000（開機輸出 `pmm: bitmap 4092 bytes at 0x0000c000`）。0xB000 是 Step 9 的位置。paging.c 檔頭註解也寫 0xB000（程式碼不改，正文可註明）。【影片 mape】
- 圖 10.7「只有畫出來的四塊有映射」：有映射的是三段（0–4 MB、0xC0001000、0xD0000000），第四塊 0xC0000000 是已解除的；和 10.4 的 info mem「只有這三段」一致。【影片 mape】
- 10.2 面試框「166 行的 paging.c」：commit e4cfd88 的 paging.c 是 188 行（節錄自己就到第 188 行）。【影片 mape】
- 10.10「新的 page table 沒清 0…（推論，這一章沒有實測）」：實測了（`step10/exp/`）：讓那一頁留著 0x00102003，不清 0 的話，讀從沒映射過的 0xC0005000 讀到 0xcafebabe，沒有 #PF；有清就 #PF。可改成實測。【影片 junk】

## Step 11
- 自我測驗 3「kmalloc(81) 湊成 96，112 < 128，整塊給出去，多出來的 16 bytes 是內部碎片」：照測驗 1 自己的算法（48 − 33 ＝ 15，拿到的減要的），是 112 − 81 ＝ 31 bytes（湊整 15 ＋ 沒切開 16）。【影片 frage】
- 11.10「切開之後沒更新後一塊的 prev…串列斷掉（推論）」：實測（`step11/exp/`）：串列沒斷，是該合併的沒合併：free all 之後剩 2 塊、4064 bytes，自我測試 FAIL。可改成實測。【影片 prevrun】
- 11.10「heap 長大時沒有映射新頁…（推論）」：實測證實：kmalloc(10000) 切開時寫 0xE0002720 的標頭就 #PF（not-present, write, kernel）。可改成實測。【影片 nomap】
- 11.8 ②「heap 本身其實沒有壞，kfree 與合併照樣正確」：完整輸出證實了，沒問題。

## Step 12（實驗都在 `step12/exp/`）
- 12.8 ③「兩次 CPU Reset：一次是開機，一次是 reboot」：錯。QEMU 光是開機就記 2 次（沒打 reboot、直接 quit 也是 2）；加了 `-no-reboot`，打 reboot 還是 2 次（QEMU 直接結束，不做那次重設）；不加才變成 4 次。能證明 reboot 有效的是「QEMU 自己以 0 結束」和「rebooting... 之後沒有下一行」。【影片 resete、resetrun】
- 12.4「少了 len > 0…下一個字會寫到 line[0xFFFFFFFF]…（推論）」、12.9「之後的字寫到緩衝區前面」：實測不是。len 變成 0xFFFFFFFF 之後，`len < SHELL_LINE_MAX` 不成立，後面打的字全部不收、不印；按 Enter 時 `line[len] = 0` 寫到前面 1 byte（那裡本來就是 0），然後重新執行上一行留下來的內容。提示字元被擦掉一格是對的。【影片 emptye、emptyrun】
- 12.10「指令跑多久都不會掉按鍵」、圖 12.2「指令跑多久都沒關係」：緩衝區只有 64 個 scancode（32 次按鍵）。實測讓 echo 跑 10 秒、期間打 40 個 a，只剩 32 個。自我測驗 5 自己寫的才對。【影片 slowe、slow】
- 「一句話」與 12.10「17824 bytes」：12.1 的建置輸出是 17920。【影片 slowe 一起講】
- 12.9「parse 沒檢查參數個數…kernel 莫名壞掉（推論）」：實測拿掉檢查、打 25 個參數，這次沒有任何症狀（shell_run 永遠不返回，推測蓋到的都是用不到的東西）。越界是真的，但不一定看得到，可以改成這樣寫。【影片 argvrun】

## Step 13（實驗都在 `step13/exp/`，用真的 i686-elf-gcc 15.2.0）
- 13.8、13.10「在自己的堆疊上釋放自己…隨機的地方壞掉…（推論）」：在這個 kernel 裡實測不會。task_exit 先 kfree 自己的堆疊（中斷關著），自我測試照樣 PASS：換走之前沒有別人能 kmalloc，kfree 也不清資料。規則仍然對（中斷開著、多顆 CPU、或 kfree 會填資料時就會出事），但要寫清楚前提。【影片 selfe、selfrun】
- 13.9 圖 13.9 的競態是示意，沒有實測：可以補實測。兩個 task 搶著 kmalloc／kfree 3 秒，有鎖 131 萬次沒事；拿掉關中斷，三次跑都壞，其中兩次 `#PF at 0x45454545`（task E 填的字 'E' 被當成 heap 的指標）。【影片 racerun】
- 圖 13.3 說明「前面三行把舊 task 的狀態留在它自己的堆疊上」：是前面 7 條（4 個 push、2 個讀參數、1 個存 esp）；「後面五行」對。【影片 swc 旁註】
- 自我測驗 3「TASK_SLICE 改成 1…30 個 tick 會換 30 次」：實測 C、D 各 10 次（加 kernel 10 次），正確。
- 13.2「payload 約 22 KB（22564）」等大小是替身工具鏈的數字。

## Step 14（實驗都在 `step14/exp/`，真的 i686-elf-gcc 15.2.0）
- **kernel 的漏洞（main 上還在，kernel/isr.c 第 110 行）**：14.8「除錯（#DB）…剛好發生在 ring 3 時，不是程式做錯了什麼…不該結束程式」。結果是走到最後的停機：ring 3 用 `popfl` 把 TF 打開，觸發 #DB，整台機器停住（`Unrecoverable fault. System halted.`）。教材與「兩次都只有它被結束，kernel 繼續」的保證有這個例外。文件要寫明；程式要不要改，由使用者決定。【影片 dbe、dbrun】
- 14.9「忘了 ltr…ring 3 第一次被中斷就重開機（推論）」：QEMU 8.2.2 實測不是重開機，是 QEMU 自己中止：`qemu: fatal: invalid tss type`（TR = 0000）。真機上會怎樣沒有實測。【影片 ltrrun】
- 14.5「第 105 行；不開的話 ring 3 的程式收不到計時器」、14.9「iret 的 eflags 沒開 IF（推論）」：把 IF 清成 0 確實卡住（EFL=00000093）。但第 105 行的 `orl $0x200` 拿掉照樣 PASS：trampoline 已經 sti，pushfl 推的本來就是 IF=1。那一行是保險，可以補一句。【影片 ifrun】
- 圖 14.5「useresp = 0x40002ffc」：實測 0x40003000（ring3.S 從來不 push，useresp 就是 enter_user 給的堆疊頂）。【影片沒講】
- 14.4 esp0 實驗的 #GP eip=0x0008FF2D 是替身工具鏈；真工具鏈是 #PF at 0xffb40000、eip=0x0008FFAD。結論一樣，症狀會隨編譯器變。【影片 esp0run】

## Step 15（實驗都在 `step15/exp/`，真的 i686-elf-gcc 15.2.0）
- 15.3 反組譯輸出的 ④–⑦ 標錯一行：原稿 `marks=2,4,5,10,11,12,13` 應該是 `2,4,5,11,12,13,14`。現在 ④「eax = 1」標在 `jne`、⑤「ecx = 0x400001ff」標在 `mov $0x1,%eax`、⑥「ebx = 1」標在 `mov …,%ecx`、⑦「進 kernel」標在 `mov %eax,%ebx`。【影片 abie、abic】
- 15.5 noret 實驗：回傳值全錯，但自我測試照樣 `[test] PASS: syscall`（它只檢查結束碼），抓到的是 tests/boot.expect。值得補一句。【影片 noret】
- 15.8「號碼沒檢查範圍…（推論）」：實測證實：呼叫 99 號，kernel 跳到 0x2030206C（一段文字「l 0 」被當成函式指標），#PF 停機。可改成實測。【影片 nrrun】
- 圖 15.6「第 4 列是推論，hello 沒有測」：實測 write(1, 0xFFFFFFF0, 32) 回 -14。可改成實測。【影片 check】
- 自我測驗 1（int 0x0E → #GP）：實測符合，error code 0x72 ＝ 0x0E × 8 ＋ 2。【影片 q1】

## Step 16（實驗都在 `step16/exp/`，真的 i686-elf-gcc 15.2.0）
- 16.3 ⑧「日期 224 ]（0x5DE0）」、圖 16.5「5DE0」與 svg_step16.py 的 aria-label：應該是 0x5D94。224 是八進位＝0x94、`]`＝0x5D；而且 2026-12-20 ＝ (46<<9)|(12<<5)|20 ＝ 0x5D94（0x5DE0 的「日」是 0，不合法）。【影片 datee】
- 16.2「如果改推偏移，第 4 次就超過 0xFFFF 繞回 0」、圖 16.2「第 4 次就會繞回 0」：每次 16 KB，偏移 0、0x4000、0x8000、0xC000，第 4 次剛好讀到 0xFFFF 結束，第 5 次才繞回 0。實測：改推偏移，kernel（剛好 64 KB）沒壞，RAM disk（128 KB，八次）才壞：`fat: no boot sector signature`。【影片 wrape、wraprun】
- 16.2、16.3、16.4、16.6 的四個面試框只有題目和「可以順便問」，沒有答案（Step 17 的三個也是）；其他章都有答案。要補。【影片 qa1、qa2 回答了兩題】
- 16.5 ③「cat 也會…印出 broken FAT chain（推論）」、16.8「cluster 從 0 算起」「讀超過檔案大小」（推論）：三條都實測證實，可改成實測。【影片 infer】
- 自我測驗 4（多放 A.TXT）：實測符合：A.TXT 2 9、NOTES 16 23 30 37、README 44。【影片 q3】

## Step 17（實驗都在 `step17/exp/`，真的 i686-elf-gcc 15.2.0）
- 17.2、17.3、17.6 的三個面試框只有題目，沒有答案。要補。【影片 qa1、qa2 回答了兩題】
- 17.8「只複製 filesz，忘了清 .bss（推論）」：實測，直接拿掉清 0，自我測試照樣 PASS（配到的頁框那一段剛好是 0）；先讓 PMM 把還回來的頁填 0xAA，才印出 `.bss is not zero`、結束碼 -2。可改成實測，並寫明「測試不一定抓得到」。【影片 bssrun】
- 17.6 ②「換一個把進入點也一起改掉的檔案，就會走到 pd_map…錯誤訊息變成 out of memory」：實測證實：`elf: EVIL.ELF: out of memory`，而且自我測試因為錯誤碼不對判成 NOT rejected。【影片 evilrun】
- 17.8「行程結束沒收回頁框（推論）」：實測拿掉 pd_destroy，兩份 COUNTER 少了 10 個頁框，自我測試 FAIL。【影片 leakrun】
- 自我測驗 1（5 個頁框）、測驗 2（data 放 0x40000F00）：實測都符合。【影片 q1、q2】

## Step 18（實驗都在 `step18/exp/`，真的 i686-elf-gcc 15.2.0）
- 18.8「直接寫常數進 CR0：設完 WP 下一條指令就當機…PE、PG 被一起清掉（推論）」：PE、PG 確實被清掉（6 秒後 CR0=00010010），但不是下一條就當機：kernel 在一對一映射裡，CS 的描述符又還快取著，照樣往下跑，連「CR0.WP = 1」都印得出來。直到 0xC0000000 的映射測試讀回 0、`[test] FAIL: paging`，之後才亂掉。【影片 conste、construn】
- 「這一章不講」：「這本書不做 fork」過期：Step 26 做了 fork 與 copy-on-write，用的就是這一章的 WP。面試框「myVibeOS 沒有 copy-on-write」也要改成「這一步還沒有，Step 26 才做」。【影片 forke】
- 18.4 ③「eax 是 0x40000001：剛寫完第一個 byte、指標往前推了一格」：第一個 byte 沒寫成功。gcc 先把指標加一，再執行 `mov %bl,-0x1(%eax)`，出事的就是寫第一個 byte。【影片 nowcheck 旁註】
- 18.8「改了 PTE 沒 invlpg…（推論）」：實測證實：拿掉 pd_map 的 invlpg，收回 W 之後 kernel 照樣寫得進去（0x22222222），沒有 #PF；而且自我測試還是 PASS。【影片 tlbrun】

## Step 19（實驗都在 `step19/exp/`，真的 i686-elf-gcc 15.2.0）
- 19.5 ①「第一次 close(3) 印出 0 之前，第二次 close(3) 已經在 kernel 裡」：反了。輸出是 `close(3) = 0kfree: double free…`：0 先印出來，第二次 close 才進 kernel，警告印在「, close(3) again = 」這串字之前。原因在使用者程式：`more(", close(3) again = ", close(fd))`，C 先算完參數才呼叫 more。【影片 twicee】
- 19.7「fd 沒檢查範圍就當索引（推論）」：實測 close(-1) 真的拿到 PCB 的 arg（0x40000000，程式的進入點）去 kfree。比教材說的更糟的是另一頭：files[8] 是 PCB 的 next，close(8) 把排程的環剪斷，整台停機。【影片 rangerun】
- 19.7「新 PCB 的 fd 表沒清（推論）」：實測證實，kfree 一串怪位址；其中 0x453e3730 就是 Step 11 自我測試寫的 i × 7。【影片 clearrun】
- 19.7「讓 fat_read 直接寫使用者的位址（推論）」：實測證實：讀進唯讀的 text 頁，#PF（protection, write, kernel），停機。【影片 directrun】
- 圖 19.4、19.2「I/O 重導向依賴『最小的空號』」：說的是傳統 close(1) 再 open 的做法，沒錯；但這本書的 Step 27 用的是 dup2，可以補一句，免得讀者以為後面會照這個做。【影片 small 已改寫】

## Step 20（實驗都在 `step20/exp/`，真的 i686-elf-gcc 15.2.0）
- 20.1、20.6「兩個 task 同時讀鍵盤會互踩，這個在 QEMU 裡測不出來，只修、沒有測試」：測得出來。在「讀 buf[tail]」與「tail++」之間塞兩千萬圈的空迴圈，每次都重現；同樣的空迴圈加上關中斷就沒事。【影片 raceold】
- 20.6、圖 20.8「同一個字給了兩個人，下一個字誰都沒拿到」：只講了緩衝區裡還有下一個字的情況。平常一次只有一個字：tail 被推兩次就超過 head，`tail != head` 一直成立，整圈 64 格的舊按鍵全部重播（實測：之前打的 run echoline 又跑出來一次）；而且 `head - tail` 變成很大的數，IRQ1 以為滿了，新按的鍵全丟。要補這一種。【影片 racewhy】
- 20.7「等完才檢查結束碼的指標（推論）」：實測證實：-14 之後再 wait 是 -10，結束碼沒了。【影片 waitrun】
- 20.7「從鍵盤拿了字才發現交不出去（推論）」：實測證實：打 hi there，程式只讀到 i there。【影片 keyrun】
- 20.3「行程表只有 8 格，沒人收的 zombie 很快就會讓 spawn 回 -12」：實測，程式自己佔 1 格，第 8 次 spawn 就是 -12。【影片 fullrun】
- 20.6「決定誰有權讀鍵盤（前景行程）…這本書不做」：讀的部分對；但 Step 28 有做「前景」（Ctrl+C 送給誰）。可以補一句。

## Step 21（實驗都在 `step21/exp/`，真的 i686-elf-gcc 15.2.0）
- 21.6 ⑤「這個迴圈會一直持續下去。shell 每次活不到一秒」：這個實驗裡不對。shell 要存進 line 才會出錯，也就是收到按鍵才死；沒有按鍵就好好等著。實測打 l、s、Enter 三個鍵，再等 15 秒：一共只啟動 4 次，最後停在提示字元。圖 21.8 的時間軸同樣要改。要示範「一直重啟」得讓 shell 一啟動就壞：15 秒 14 次。【影片 looperr、dierun】
- 21.6「沒有這一秒，它會以 CPU 的速度重複（推論）」：實測一啟動就壞的 shell，拿掉那一秒，15 秒重啟 258 次（有等是 14 次）。每次還是要等下一個 tick，所以不是「CPU 的速度」，但畫面確實會被洗掉。【影片 dierun】
- 21.4「清 0 那一步看不出效果（名字印到 0 就停）」、21.7「結構沒清成 0：症狀看起來一切正常（推論）」、圖 21.6：不對。copy_name 只抄字、不補結尾的 0，那個 0 就是靠 zero() 來的。實測拿掉 zero()，ps 的名字後面立刻接著亂碼；而且 readdir 多出來的 byte 裡有一個 heap 的位址 0xe0001034。【影片 zeroe、zerorun】
- 21.5「shell 的一次 read 就把 hi 也拿走，ECHOLINE 永遠等不到」：實測證實（sleep 時先打好 run echoline、hi）。【影片 fastrun】
- 自我測驗 4（刪掉 SHELL.ELF）：實測和教材說的一樣。
- 21.8「為最後一章『寫進去的檔案重開機之後還在』做準備」：過期。那是 Step 23，後面還有 24–28 五章。【影片 end 用「再下一章」】

## Step 22（實驗都在 `step22/exp/`，真的 i686-elf-gcc 15.2.0、QEMU 8.2.2）
- 自我測驗 2「FAT 要讀它的磁區 7（根目錄）」：錯。磁區 7 是資料區的第一個（22.1 的輸出就寫 `data from sector 7`）；根目錄是磁區 1 + 2 × 1 = 3，實際讀的是 LBA 132（實測每一次讀的 LBA：129、130、132、136…）。改成「磁區 3（根目錄）→ 129 + 3 = 132」。【影片 rooterr】
- 22.3 ③「之後每一次讀都差一個」、圖 22.3、自我測驗 3（標推論）：不是每次差一個，是「一次 0、一次舊的」交替。原因：上一個命令的資料還沒拿走（DRQ = 1）時，QEMU 直接忽略新命令（hw/ide/core.c `ide_bus_exec_cmd`，v8.2.2 第 2153–2159 行）；DRQ = 0 時讀資料暫存器得到 0（`ide_data_readw`）。實測和教材同樣情形的一遍：要 129 拿到 0；要 129 拿到 129（命令被忽略，拿的是上一次的）；要 130（FAT）拿到 0，不是教材說的 boot sector；要 132（根目錄）拿到 130（FAT）。【影片 drqerr、drqrun】
- 22.3 實驗的輸出每次都不一樣：5 遍裡有 4 遍是「前面一段 0，後面才是資料的開頭」，掛載就失敗。要註明「重跑不一定和存檔一樣」。【影片 drqrun】
- 22.2 面試框「一個磁區 256 次 I/O 讀，每次約 1 微秒」和 22.3「讀 4 次大約 400 ns」（ata.c 註解：每次約 100 ns）對不上，差十倍。都只是量級（舊 ISA 匯流排約 1 µs；PIO mode 4 一個週期 120 ns），要寫明各指什麼。【影片不引用 1 微秒】
- 22.6「LBA 的高 4 位沒放…小映像永遠測不出來（推論）」：實測證實。用 9 GB 的稀疏映像就測得出來：要 LBA 16777345，拿到 LBA 129 的 VIBEOS。【影片 highrun】
- 22.3「少等 400 ns、送命令前不等 BSY，在 QEMU 裡都看不出差別」、22.5「少了 flush 測不出來」：實測，三種各拿掉一個，都是 14 項 PASS。【影片 toleran】

## Step 23（實驗都在 `step23/exp/`，真的 i686-elf-gcc 15.2.0；「斷電」＝kernel 停在一半，再從主機讀 disk.img）
- 23.3、圖 23.5、自我測驗 3「斷在 FAT 之後、目錄項之前：新配的 cluster 沒有目錄項指到，漏掉了；檔案和寫之前一樣；沒有檔案的內容是錯的」：只在「空檔案第一次寫」時對（實測：0 bytes、漏 1 個）。另外兩種情況：
  - 已經有內容的檔案變長：新的 cluster 接在自己的鏈後面，沒有漏掉，刪檔時會一起還（實測：500 bytes、鏈 2 個 cluster、漏 0 個）。
  - 蓋掉已經有的內容：資料是直接寫在原地，斷電後內容已經變了一部分（實測：`CUT new old!`）。寫入順序保護不了這一種，要靠日誌或 copy-on-write。【影片 cuterr、cutrun】
- 23.8「先改目錄項再寫資料（推論）」：實測證實，而且很嚇人：讀出來的是剛刪掉的那個檔案的內容（`my secret pa`）。刪檔只改 0xE5 和 FAT，資料還在碟片上。【影片 revrun】
- 23.8「寫 12 位元的項目蓋掉隔壁：隔壁是空的就看不出來（推論）」：實測，開機測試（BIG.TXT、WFILE）全部照過。要兩個檔案輪流變長才會壞：B.TXT 只剩 1 個 cluster、write 回 -5、8 個 cluster 沒人用。原因不是「隔壁是空的」：同一個檔案連續的 cluster 也互為隔壁，只是接鏈時又把值寫了一次、補回來了。建議開機測試加上「兩個檔案輪流寫」。【影片 nibrun】
- 23.8「沒把舊的最後一個接上（推論：讀到一半就說鏈斷了）」：實測 BIG.TXT 讀回 DIFFERENT、漏掉 3 個 cluster。【影片 linko】
- 自我測驗 1「一個 512 bytes 的空檔案寫入 512 bytes」：語句矛盾，改成「一個空檔案，寫入 512 bytes 之後…」。【影片 q1】
- 23.9「往下走的方向很多：用 IRQ14…管線、重導向、argv」：Step 24–28 已經做了 argv、等硬碟時睡著、管線與重導向，補一句指過去。

## Step 24（實驗都在 `step24/exp/`，真的 i686-elf-gcc 15.2.0）
- 圖 24.7「堆疊長過頭會撞到 #PF，不會悄悄蓋掉 heap」：只對「一點一點往下長」成立。一次宣告一個 9000 bytes 的陣列，會直接跳過空的那一頁，寫進 heap，沒有任何錯誤（實測：heap 被蓋掉 500 bytes；每層 1000 bytes 的遞迴則會撞到 #PF）。這就是 Stack Clash。GCC 用 `-fstack-clash-protection` 讓大陣列一頁一頁碰。process.c 第 176 行註解也只說「超過一頁時」。【影片 guarderr、guardrun】
- 24.3「如果先換了 CR3 才去讀 argv…不會出錯，只會拿到別的東西」、24.9 第一條（推論）：對一半。整個 argv 都晚讀：拿到空的（argc = 0），沒有錯誤。指標先讀好、只有字串晚讀：位址在新程式裡沒有映射，kernel 自己 #PF，整台停機。【影片 lateerr、laterun】
- 24.9「只檢查 argv 陣列，沒檢查每一個指標（推論）」：實測證實：程式把 kernel 裡的字串印了出來。【影片 leakrun】
- 24.5 面試框「五次 malloc 只有第一次進 kernel」：實測確認（第 6 次的 10000 bytes 才再進一次）。【影片 mallocrun】

## Step 25（實驗都在 `step25/exp/`，真的 i686-elf-gcc 15.2.0）
- 25.11「在借用別人 CR3 的時候拿鎖：呼叫者自己的程式碼被改掉（推論）」、圖 25.12：這個 kernel 裡不是這樣。呼叫者的 text 是唯讀，Step 18 開了 CR0.WP，kernel 一寫就 #PF（protection, write, kernel），整台停機（實測）。把 CR0.WP 關掉，才會真的蓋掉：父、子兩個行程都壞掉（實測）。【影片 cr3err、cr3run】
- 25.11「在中斷 handler 裡睡：按鍵或時鐘從此停住（推論）」：看是哪一個中斷。IRQ0 裡睡：EOI 沒送，計時器不再來，它等的時間永遠不到，整台停住（實測）。IRQ1 裡睡一秒：IRQ0 優先權比較高，照樣進得來，一秒後醒來，字晚到但一個都沒少（實測）。【影片 irqrun】
- 25.11「殺掉睡著的 task，沒從 queue 拿掉」：實測證實（the second one NEVER woke up）。【影片 killrun】

## Step 26（實驗都在 `step26/exp/`，真的 i686-elf-gcc 15.2.0）
- 26.9「exec 先拆舊的位址空間：打錯檔名，整個程式就不見了…沒有地方可以回去回報錯誤（推論）」、圖 26.11：實際更隱蔽。頁框還回去，內容還在，所以 exec 照樣回 -2、程式還印得出 still here；等別的程式啟動、拿到同一批頁框，它才莫名其妙 #GP（實測：spawn COUNTER 之後死掉）。【影片 execerr、execrun】
- 26.5「Step 18 開了 CR0.WP…如果沒開，kernel 會不聲不響地寫進共用的頁」：在這個 kernel 裡還要再加一個條件。只關 WP、user_range_ok 照樣查可不可寫，read 還是回 -14（實測）。要連 user_range_ok 都放行 COW 的頁，才會安靜地寫進去（實測：父行程的頁變成 `01 how a f`）。反過來，WP 開著、user_range_ok 放行，結果是對的：kernel 的寫入會 #PF，cow_break 照樣分開。【影片 wperr、wprun】
- 自我測驗 2（抄 3 頁、父行程 100 次 page fault）：實測一樣：子行程抄 3 頁，父行程抄 0 頁、改回可寫 100 頁。【影片 q2】
- 26.7「refs 忘了加…kfree 一塊已經還掉的記憶體」：實測，double free 警告出現了，但 FORK 的測試還是 PASS（heap 的檢查擋掉了）。可以建議測試也檢查這件事。【影片 refsrun】

## Step 27（實驗都在 `step27/exp/`，真的 i686-elf-gcc 15.2.0）
- 27.8「dup2 沒處理兩個一樣：下一次用那個 fd 就讀到壞掉的物件（推論）」：實際更難發現。物件被釋放之後，下一次 open 拿到同一塊記憶體，舊的 fd 就變成新的檔案：README 的 fd 讀出 NOTES 的內容，沒有任何錯誤（實測）。【影片 duperr、duprun】
- 27.8「寫檔失敗不說（推論）」：實測現在的程式：磁碟滿了，每次都印 write error；但半個檔案（11776／16164 bytes）留在磁碟上，沒有刪。可以補一句。【影片 fullrun】
- 自我測驗 2（PIPE_SIZE 改 4096）：實測一樣：1600 bytes 的過了；換成 16 KB 的 SHELL.ELF 又卡住。【影片 q2】
- 27.3「兩個行程輪流睡、輪流叫醒」：實測 cat notes.txt | wc，讀的人睡 3 次、寫的人睡 3 次。【影片 ring】
- 27.6「exit | wc 結束的只是那個子行程」、27.7「echo echo hi | shell」：實測都對。

## Step 28（實驗都在 `step28/exp/`，真的 i686-elf-gcc 15.2.0）
- 28.9「目前限制」漏了一條最嚴重的：任何使用者程式用 `pushfl; orl $0x100; popfl` 打開 TF，下一條指令就 #DB，isr.c 第 110 行把 1 號例外當成「不是程式的錯」，整台停機（實測，這個 commit 與 main 都還在；和 Step 14 是同一個洞）。28.6 的 sigreturn 有把 TF 濾掉，popf 這條路沒有人擋。教材至少要在「目前限制」寫明；要不要改 kernel 由使用者決定。【影片 holeerr、holerun】
- 28.5「不然…把 4 KB 的堆疊用完」：實測證實：不擋著的話，處理函式一層疊一層，被結束（no usable stack）；擋著的話跑 500 次都沒事。【影片 nestrun】
- 自我測驗 4：實測一樣：cat 什麼都沒印。signal.c 註解「處理函式位址指錯，只害到自己」：實測也對。
