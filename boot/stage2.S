/* =============================================================================
 * stage2.S — Stage 2（Step 3：開 A20、建 GDT、切換到 32-bit Protected Mode）
 * =============================================================================
 *
 * 【這一步要做什麼？】
 *  Step 2 結束時我們還在 16-bit Real Mode——只能定址 1MB、沒有記憶體保護。
 *  Step 3 的任務是把 CPU 切換到 32-bit Protected Mode，這是日後跑 C kernel 的前提。
 *  切換需要三件事，缺一不可：
 *    ① 開啟 A20 線              → 否則存取 1MB 以上的位址會「繞回」(wrap around)
 *    ② 建立並載入 GDT           → Protected Mode 改用「描述符表」定義區段，不再是段×16
 *    ③ 設 CR0.PE 後立刻 far jump → 真正切到 32-bit，並用 far jump 清空 pipeline、換上新 CS
 *
 * 【怎麼證明切換成功？】
 *  進入 32-bit 後就不能再用 BIOS int 0x10 印字了（BIOS 服務只在 real mode 可用）。
 *  所以改用兩種「裸機」輸出，把同一行字寫出去：
 *    - VGA 文字緩衝區 0xB8000：在「有螢幕的 QEMU」上看得到（也順便預習 Step 5）。
 *    - 序列埠 COM1 (0x3F8)    ：讓「無圖形介面」的環境（make run / 自動化驗證）也擷取得到。
 *  只要看到 "[PM] ..." 這行，就代表 far jump 之後的 32-bit 程式碼確實跑起來了。
 *
 * 【它是怎麼被載入的？】（同 Step 2）
 *  Stage 1 用 int 0x13 把本檔讀到實體位址 0x7E00，再 ljmp 跳進來。
 *  本檔連結在 0x7E00（見 stage2.ld），所以程式內所有標籤位址才會算對。
 * =============================================================================
 */

/* GDT 裡每個描述符 8 bytes；「選擇子」就是描述符在表中的 byte 位移。
 * 第 0 個是 null(0x00)，第 1 個 code(0x08)，第 2 個 data(0x10)。 */
.set CODE_SEL, 0x08
.set DATA_SEL, 0x10

.code16
.global _stage2

/* -----------------------------------------------------------------------------
 * _stage2：Stage 1 用 ljmp 跳進來的進入點（位於 0x7E00，仍是 16-bit Real Mode）
 *   進來時 DS/ES/SS=0、SP 仍是 Stage 1 設好的 0x7C00，可直接沿用。
 * --------------------------------------------------------------------------- */
_stage2:
    movw    $msg_rm, %si
    call    rm_print            /* 用 BIOS 印出「最後一則 real-mode 訊息」 */

    call    enable_a20          /* ① 開 A20 線 */

    cli                         /* 切換期間關中斷：此時還沒有 IDT，任何中斷都會直接當機 */
    lgdt    gdt_descriptor      /* ② 載入 GDT（把表的大小與線性位址告訴 CPU） */

    /* ③ 打開 CR0 的 PE 位元(bit0)：這一刻起 CPU 進入 Protected Mode。
     *    但此時 CS 仍是舊的 real-mode 值，必須馬上用 far jump 把它換成 32-bit 選擇子。 */
    movl    %cr0, %eax
    orl     $0x1, %eax
    movl    %eax, %cr0

    /* far jump 一次做三件事：
     *   (a) 清空 CPU 的指令 pipeline（裡面可能還有用舊模式解碼的指令）
     *   (b) 把 CS 載成 CODE_SEL（32-bit 程式碼區段）
     *   (c) 跳到 32-bit 程式碼的進入點
     * 少了它，CPU 雖然 PE=1，卻還在用舊的 16-bit CS 執行 → 行為錯亂。 */
    ljmp    $CODE_SEL, $protected_mode_entry

/* -----------------------------------------------------------------------------
 * enable_a20：用「Fast A20 Gate」(I/O port 0x92) 打開 A20 線
 *
 *   早期 8086 只有 20 條位址線(A0~A19)，第 21 條(A20)不存在；存取超過 1MB
 *   的位址會自動「繞回」到低位址。後來為了相容，這條線預設被「關住」。
 *   進 Protected Mode 要定址 1MB 以上，所以必須先把 A20 打開。
 *
 *   開 A20 有三種傳統做法：
 *     - 鍵盤控制器 (port 0x64/0x60)：最古老、最囉嗦
 *     - Fast A20 Gate (port 0x92)  ：最簡單，QEMU 也支援 ← 本檔用這個
 *     - BIOS int 0x15, AX=2401     ：交給 BIOS，但不保證每台都有
 * --------------------------------------------------------------------------- */
enable_a20:
    inb     $0x92, %al
    testb   $0x02, %al
    jnz     1f                  /* bit1 已是 1 → A20 早就開了，不用再動 */
    orb     $0x02, %al          /* 設 bit1=1：開啟 A20 */
    andb    $0xFE, %al          /* 清 bit0=0：避免不小心觸發 port 0x92 的「fast reset」 */
    outb    %al, $0x92
1:
    ret

/* -----------------------------------------------------------------------------
 * rm_print：Real Mode 下用 BIOS int 0x10 印出 [DS:SI] 的 null 結尾字串（同前幾步）
 *   1:/2: 是 GAS 數字區域標籤：`1b`=往後跳回 1:、`2f`=往前跳到 2:，可重複使用不怕撞名。
 * --------------------------------------------------------------------------- */
rm_print:
    pusha
1:  lodsb                       /* (標籤 1) AL = [DS:SI]，SI++ */
    testb   %al, %al
    jz      2f                  /* 遇到 0 → 往前跳到標籤 2，字串結束 */
    movb    $0x0E, %ah
    movw    $0x0007, %bx
    int     $0x10
    jmp     1b                  /* 往後跳回標籤 1，處理下一個字元 */
2:  popa                        /* (標籤 2) 字串結束跳來這裡 */
    ret

/* =============================================================================
 * 以下是 32-bit Protected Mode 的程式碼（.code32 告訴組譯器改用 32-bit 編碼）
 * ========================================================================== */
.code32
protected_mode_entry:
    /* far jump 只換了 CS；其餘區段暫存器(ds/es/fs/gs/ss)還是 real-mode 的舊值，
     * 必須全部重設成「資料區段選擇子」，之後的記憶體存取與堆疊才正確。 */
    movw    $DATA_SEL, %ax
    movw    %ax, %ds
    movw    %ax, %es
    movw    %ax, %fs
    movw    %ax, %gs
    movw    %ax, %ss
    movl    $0x90000, %esp      /* 設一個 32-bit 堆疊（往低位址長；0x90000 以下都是可用記憶體）*/

    /* 把證明字串同時寫到「VGA 文字緩衝區」與「序列埠」。 */
    movl    $msg_pm, %esi
    movl    $0xB8000, %edi      /* VGA 文字模式緩衝區起點（flat 模式下可直接用線性位址）*/
1:
    movb    (%esi), %al
    testb   %al, %al
    jz      2f
    movb    %al, (%edi)         /* VGA：每格 2 bytes，偶數 byte = 字元 */
    movb    $0x0F, 1(%edi)      /* VGA：奇數 byte = 屬性（0x0F = 亮白字、黑底）*/
    addl    $2, %edi

    /* 序列埠輸出：直接把字元寫進 COM1 的 THR。
     * 註：QEMU 不必初始化 UART 即可輸出；真實硬體應先設定鮑率/格式並輪詢 LSR 的
     *     THR-empty 位元。這裡只是要一個「無圖形介面也擷取得到」的存活證明。 */
    movw    $0x3F8, %dx
    outb    %al, %dx

    incl    %esi
    jmp     1b
2:
    /* 任務完成，停在這裡等待。Step 4 會從這個 32-bit 進入點接到 C kernel。 */
    hlt
    jmp     2b

/* -----------------------------------------------------------------------------
 * GDT（Global Descriptor Table）：三個「flat」描述符
 *
 *   Protected Mode 用描述符定義每段區段的 base(基底)、limit(長度)、權限。
 *   我們採用最單純的「flat model」：base=0、limit=4GB，等於讓區段化形同虛設，
 *   之後可以把整個 4GB 當成一塊連續空間、直接用線性位址。
 *
 *   每個描述符 8 bytes，欄位被拆散成這種「歷史遺留」的排列（為了相容 80286）：
 *     limit[15:0] | base[15:0] | base[23:16] | access | flags+limit[19:16] | base[31:24]
 * --------------------------------------------------------------------------- */
.align 8
gdt_start:
gdt_null:                       /* 0x00：第一個描述符依規定必須全 0 */
    .quad 0

gdt_code:                       /* 0x08：程式碼區段，base=0、limit=0xFFFFF×4KB=4GB */
    .word 0xFFFF                /*   limit[15:0] */
    .word 0x0000                /*   base[15:0]  */
    .byte 0x00                  /*   base[23:16] */
    .byte 0x9A                  /*   access=10011010：P=1,DPL=0,S=1,type=1010(可執行/可讀) */
    .byte 0xCF                  /*   flags+limit[19:16]=11001111：G=1(4KB),D=1(32-bit),limit=0xF */
    .byte 0x00                  /*   base[31:24] */

gdt_data:                       /* 0x10：資料區段，base=0、limit=4GB */
    .word 0xFFFF
    .word 0x0000
    .byte 0x00
    .byte 0x92                  /*   access=10010010：P=1,DPL=0,S=1,type=0010(可讀寫) */
    .byte 0xCF
    .byte 0x00
gdt_end:

gdt_descriptor:                 /* lgdt 要的 6-byte 運算元：limit(2 bytes) + base(4 bytes) */
    .word gdt_end - gdt_start - 1   /*   limit = 表的總大小 - 1 */
    .long gdt_start                 /*   base  = GDT 的線性位址（已連結在 0x7E00 之上） */

/* -----------------------------------------------------------------------------
 * 字串資料
 * --------------------------------------------------------------------------- */
msg_rm:
    .asciz "Stage2 (real mode): enabling A20, loading GDT, entering protected mode...\r\n"
msg_pm:
    .asciz "[PM] 32-bit protected mode active!\r\n"

/* 補零到剛好 2 個磁區(1024 bytes)，與 boot.S 的 KERNEL_SECTORS(=2) 保持一致。 */
.org 1024
