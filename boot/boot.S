/* =============================================================================
 * boot.S — Stage 1 Bootloader（Step 2：從磁碟載入 Stage 2；Step 16：改用 LBA，順便載入 RAM disk）
 * =============================================================================
 *
 * 【Step 1 → Step 2 的演進】
 *  Step 1 的 bootloader 只會印一行字就停機。但真正的 kernel 一定大於
 *  512 bytes，塞不進這唯一的開機磁區。所以 bootloader 的真正職責是當「第一棒」：
 *  用 BIOS 磁碟服務把後面更大的程式（這裡叫 Stage 2）從磁碟讀進記憶體，再跳過去。
 *
 * 【Step 16 的改變】
 *  Step 2 用 CHS（AH=02h）一次讀完，上限是第一條磁軌的 62 個磁區。kernel 到 Step 15 已經 27 KB，
 *  再加檔案系統就放不下。現在改用 LBA 擴充讀取（AH=42h）：磁區直接用編號 0、1、2…，
 *  一次最多讀 CHUNK 個，分好幾次讀，每次把目的地的段往前推。讀兩段：
 *    ① LBA 1 起 KERNEL_SECTORS 個 → 0x7E00（Stage 2 + kernel）
 *    ② 接著 RAMDISK_SECTORS 個   → RAMDISK_ADDR（FAT12 映像，kernel 當成 RAM disk）
 *  數字都在 kernel/layout.h（所以這個檔改成先過 C preprocessor 再組譯）。
 *
 * 【三大觀念】
 *  ① int 0x13 是 BIOS 的磁碟服務。AH=41h 問有沒有擴充、AH=42h 照 DAP（磁碟位址封包）讀、AH=00h 重置。
 *  ② LBA 定址：磁區從 0 起連續編號（LBA 0 就是 bootloader 自己），不用再換算磁柱/磁頭/磁區。
 *  ③ 開機磁碟號碼不要寫死 0x80——BIOS 已經把正確值放在 DL，直接用它。
 *  代價：BIOS 一定要有 LBA 擴充（QEMU 的 SeaBIOS 與近二十多年的硬碟開機都有；從軟碟開機通常沒有，
 *  這時 Stage 1 印出 no BIOS LBA extensions 停機）。
 * =============================================================================
 */

#include "layout.h"

.code16
.org 0x0000
.global _start

/* 一次讀 CHUNK 個磁區（16 KB）。DAP 的「目的地」是 段:偏移，偏移固定 0，
 * 每讀完一次段就加 CHUNK × 512 / 16 = 0x400，所以不會有偏移繞回 0 的問題。 */
.set CHUNK, 32

/* -----------------------------------------------------------------------------
 * _start：CPU 從這裡開始執行
 * --------------------------------------------------------------------------- */
_start:
    cli                         /* 設定 SS:SP 期間先關中斷，避免用到半成品堆疊 */
    xorw    %ax, %ax
    movw    %ax, %ds            /* DS = 0 */
    movw    %ax, %es            /* ES = 0 */
    movw    %ax, %ss            /* SS = 0 */
    movw    $0x7C00, %sp        /* 堆疊從 0x7C00 往低位址長，不會踩到 0x7E00 的 Stage 2 */
    sti

    /* --- 保存開機磁碟號碼 ---
     * 上面初始化區段/堆疊的指令都不會動到 DL，所以此刻 DL 仍是 BIOS 給的原值。
     * 馬上存進記憶體，之後即使 int 0x10 / int 0x13 弄髒暫存器也不怕。
     */
    movb    %dl, boot_drive

    movw    $msg_load, %si
    call    print_string

    /* --- ① 問 BIOS 有沒有 LBA 擴充：AH=41h、BX=0x55AA；有的話 CF=0、BX 變成 0xAA55 --- */
    movb    $0x41, %ah
    movw    $0x55AA, %bx
    movb    boot_drive, %dl
    int     $0x13
    jc      no_lba
    cmpw    $0xAA55, %bx
    jne     no_lba
    testw   $1, %cx             /* CX 的 bit 0：支援 AH=42h 這一組（用 DAP 存取）*/
    jz      no_lba

    /* --- ② Stage 2 + kernel：LBA 1 起，到 0x07E0:0000 = 0x7E00 --- */
    movw    $1, %ax
    movw    $KERNEL_SECTORS, %cx
    movw    $KERNEL_LOAD_SEG, %dx
    call    read_lba

    /* --- ③ RAM disk：緊接在 kernel 後面的磁區，到 RAMDISK_SEG:0000 = RAMDISK_ADDR --- */
    movw    $(1 + KERNEL_SECTORS), %ax
    movw    $RAMDISK_SECTORS, %cx
    movw    $RAMDISK_SEG, %dx
    call    read_lba

    movw    $msg_ok, %si
    call    print_string
    /* far jump 到 Stage 2：同時設好 CS=0、IP=0x7E00 */
    ljmp    $0, $0x7E00

no_lba:
    movw    $msg_nolba, %si
    call    print_string
    jmp     halt

read_fail:
    movw    $msg_err, %si
    call    print_string
    jmp     halt

/* -----------------------------------------------------------------------------
 * read_lba：從 LBA AX 起讀 CX 個磁區到 DX:0000，一次最多 CHUNK 個
 *   每一次：把這次的數量、段、LBA 填進 DAP，int 0x13 AH=42h（DS:SI = DAP）。
 *   一次不跨 64 KB 邊界（kernel 從 0x7E00 起，第三次會碰到 0x10000：那次只讀 1 個磁區）。
 *   失敗就重置磁碟再試，同一次最多試 3 次；還是失敗就印錯誤停機。
 *   pusha/popa 包住 int 0x13：BIOS 可能弄髒暫存器；popa 不動旗標，CF 留得住。
 * --------------------------------------------------------------------------- */
read_lba:
1:  testw   %cx, %cx
    jz      9f                  /* 讀完了 */
    movw    %cx, %bx            /* BX = 這次讀幾個 = min(CX, CHUNK, 到下一個 64 KB 邊界還有幾個磁區) */
    cmpw    $CHUNK, %bx
    jbe     2f
    movw    $CHUNK, %bx
2:  movw    %dx, %si            /* 段每 0x1000 跨一個 64 KB 邊界；有些 BIOS 用 ISA DMA，一次傳輸不能跨過它 */
    andw    $0x0FFF, %si
    negw    %si
    addw    $0x1000, %si        /* SI = 到邊界還有幾個 16-byte 段 */
    shrw    $5, %si             /*    = 幾個磁區（一個磁區 32 段）*/
    cmpw    %si, %bx
    jbe     3f
    movw    %si, %bx
3:  movb    $3, retry_count
4:  movw    %bx, dap_count      /* 每次（包括重試）都重填：讀失敗時 BIOS 會把 dap_count 改成實際讀到的數量 */
    movw    %dx, dap_seg
    movw    %ax, dap_lba        /* LBA 的高位一直是 0（我們的磁碟只有幾百個磁區）*/
    pusha
    movw    $dap, %si
    movb    $0x42, %ah          /* AH=42h：Extended Read */
    movb    boot_drive, %dl
    int     $0x13
    popa
    jnc     5f                  /* CF=0 → 這次讀成功 */
    decb    retry_count
    jz      read_fail
    pusha
    xorb    %ah, %ah            /* AH=00h：Reset Disk System */
    movb    boot_drive, %dl
    int     $0x13
    popa
    jmp     4b
5:  addw    %bx, %ax            /* 下一次從哪個 LBA 讀 */
    subw    %bx, %cx            /* 還剩幾個 */
    shlw    $5, %bx             /* 讀了 BX 個磁區 = BX × 512 bytes = BX × 32 個 16-byte 段 */
    addw    %bx, %dx            /* 目的地的段往前推 */
    jmp     1b
9:  ret

/* -----------------------------------------------------------------------------
 * halt：停機
 * --------------------------------------------------------------------------- */
halt:
    cli
    hlt
    jmp     halt

/* -----------------------------------------------------------------------------
 * print_string：印出 [DS:SI] 指向的 null 結尾字串（用 BIOS int 0x10 / AH=0Eh）
 *   用 pusha/popa 保護所有暫存器，呼叫端不必擔心被破壞。
 *
 *   ★ GAS「數字區域標籤」：1:、2: 這種純數字標籤可以重複使用，跳躍時用方向後綴
 *     指定要找哪一個——`1b` = 往「後(backward)」找最近的 1:，`2f` = 往「前(forward)」
 *     找最近的 2:。好處是這種小迴圈不必另外取名字，也不怕跟別處的標籤撞名。
 * --------------------------------------------------------------------------- */
print_string:
    pusha
1:  lodsb                       /* (標籤 1) AL = [DS:SI]，SI++ */
    testb   %al, %al
    jz      2f                  /* 遇到 0 → 往前跳到標籤 2，字串結束 */
    movb    $0x0E, %ah          /* Teletype Output */
    movw    $0x0007, %bx        /* BH=0 頁碼，BL=0x07 白字黑底 */
    int     $0x10
    jmp     1b                  /* 往後跳回標籤 1，處理下一個字元 */
2:  popa                        /* (標籤 2) jz 2f 在字串結束時跳來這裡 */
    ret

/* -----------------------------------------------------------------------------
 * 資料區（位於 .text 內，載入後在 RAM，可讀寫）
 * --------------------------------------------------------------------------- */
boot_drive:  .byte 0            /* BIOS 給的開機磁碟號碼，runtime 寫入 */
retry_count: .byte 0            /* 剩餘重試次數 */

/* DAP（Disk Address Packet）：AH=42h 的參數不放暫存器，放在記憶體裡這 16 bytes */
dap:         .byte 0x10         /* 封包大小：16 */
             .byte 0            /* 保留，必須是 0 */
dap_count:   .word 0            /* 讀幾個磁區 */
dap_off:     .word 0            /* 目的地：偏移（一直是 0）*/
dap_seg:     .word 0            /*         段 */
dap_lba:     .long 0, 0         /* 第一個磁區的 LBA（64 位元）*/

msg_load:    .asciz "Stage1: loading kernel and RAM disk (LBA)...\r\n"
msg_ok:      .asciz "Stage1: read OK, jumping to stage2.\r\n"
msg_err:     .asciz "Stage1: DISK READ ERROR!\r\n"
msg_nolba:   .asciz "Stage1: no BIOS LBA extensions!\r\n"

/* -----------------------------------------------------------------------------
 * MBR 尾端填充與開機簽名（同 Step 1）
 * --------------------------------------------------------------------------- */
.fill 510 - (. - _start), 1, 0
.word 0xAA55
