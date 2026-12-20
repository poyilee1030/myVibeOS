/* =============================================================================
 * boot.S — Stage 1 Bootloader（Step 2：從磁碟載入 Stage 2）
 * =============================================================================
 *
 * 【Step 1 → Step 2 的演進】
 *  Step 1 的 bootloader 只會印一行字就停機。但真正的 kernel 一定大於
 *  512 bytes，塞不進這唯一的開機磁區。所以 bootloader 的真正職責是當「第一棒」：
 *  用 BIOS 磁碟服務把後面更大的程式（這裡叫 Stage 2）從磁碟讀進記憶體，再跳過去。
 *
 * 【本檔做的事】
 *  1. 初始化區段暫存器與堆疊（同 Step 1）。
 *  2. 保存 BIOS 放在 DL 的「開機磁碟號碼」。
 *  3. 用 int 0x13 (AH=02h) 從磁碟讀 KERNEL_SECTORS 個磁區到 0x7E00。
 *  4. 檢查 carry flag；失敗就重置磁碟並重試，連續失敗則報錯停機。
 *  5. 成功就 far jump 到 0x7E00 執行 Stage 2。
 *
 * 【三大觀念】
 *  ① int 0x13 是 BIOS 的磁碟服務（AH=02h 讀磁區、AH=00h 重置）。
 *  ② CHS 定址：用 磁柱(Cylinder)/磁頭(Head)/磁區(Sector) 三個座標指定位置；
 *     磁區號是 1-based（磁區 1 就是 bootloader 自己），所以 Stage 2 從磁區 2 起。
 *  ③ 開機磁碟號碼不要寫死 0x80——BIOS 已經把正確值放在 DL，直接用它，
 *     才能同時支援從硬碟(0x80)或軟碟(0x00)開機。
 * =============================================================================
 */

.code16
.org 0x0000
.global _start

/* --- 可調參數：改這裡就能載入更大的 kernel ---------------------------------
 * ⚠️ KERNEL_SECTORS 必須涵蓋「Stage 2 trampoline + C kernel」連結後的實際大小。
 *    這個數字必須和 Makefile 的 STAGE2_SECTORS 一致（Makefile 會把映像補零到這麼多磁區）。
 *    kernel 變大、超過這個磁區數時，兩邊要一起調大。
 *    （62 磁區 = 31KB；從磁區 2 起讀到磁區 63，剛好是第一條磁軌的最後一個（QEMU 的硬碟每軌 63 磁區）：
 *      有些 BIOS 不接受一次讀跨過磁軌，所以不再多讀。載入範圍 0x7E00–0xF9FF，也在 64KB 段邊界
 *      0x10000 之前。這是這種讀法的上限，再大就要分好幾次讀或改用 LBA 擴充讀取（AH=42h）。）
 */
.set KERNEL_SECTORS, 62         /* 要讀幾個磁區（Step 6：8→16；Step 9：16→32；Step 12：32→48；Step 14：48→62）*/
.set START_SECTOR,   2          /* 從第幾個磁區開始讀（1-based；磁區 1 = 本 bootloader）*/
.set LOAD_SEG,       0x0000     /* 載入位址的「段」 */
.set LOAD_OFF,       0x7E00     /* 載入位址的「偏移」：緊接在 bootloader(0x7C00~0x7DFF) 之後 */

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

    /* --- 設定讀取目的緩衝區 ES:BX = LOAD_SEG:LOAD_OFF ---
     * 讀 2 個磁區(1024 bytes) 到 0x7E00 → 0x7E00~0x8200，沒有跨越 64KB 段邊界，安全。
     */
    movw    $LOAD_SEG, %ax
    movw    %ax, %es
    movw    $LOAD_OFF, %bx

    movb    $3, retry_count     /* 最多嘗試 3 次（磁碟讀取偶爾會暫時失敗）*/

read_retry:
    movb    $0x02, %ah          /* AH=02h：Read Sectors */
    movb    $KERNEL_SECTORS, %al/* AL：要讀幾個磁區 */
    movb    $0, %ch             /* CH：磁柱(cylinder) 低 8 位 = 0 */
    movb    $START_SECTOR, %cl  /* CL：磁區號(1-based)=2；bit6-7 是磁柱高位，這裡為 0 */
    movb    $0, %dh             /* DH：磁頭(head) = 0 */
    movb    boot_drive, %dl     /* DL：磁碟號碼（先前保存的）*/
    int     $0x13
    jnc     read_ok             /* CF=0 → 讀取成功 */

    /* 失敗：重置磁碟控制器後重試 */
    decb    retry_count
    jz      read_fail           /* 重試次數用完 → 放棄 */
    xorb    %ah, %ah            /* AH=00h：Reset Disk System */
    movb    boot_drive, %dl
    int     $0x13
    movw    $LOAD_OFF, %bx      /* 保險：重設緩衝區偏移再試一次 */
    jmp     read_retry

read_fail:
    movw    $msg_err, %si
    call    print_string
    jmp     halt

read_ok:
    movw    $msg_ok, %si
    call    print_string
    /* far jump 到 Stage 2：同時設好 CS=LOAD_SEG、IP=LOAD_OFF */
    ljmp    $LOAD_SEG, $LOAD_OFF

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
msg_load:    .asciz "Stage1: reading kernel from disk...\r\n"
msg_ok:      .asciz "Stage1: read OK, jumping to stage2.\r\n"
msg_err:     .asciz "Stage1: DISK READ ERROR!\r\n"

/* -----------------------------------------------------------------------------
 * MBR 尾端填充與開機簽名（同 Step 1）
 * --------------------------------------------------------------------------- */
.fill 510 - (. - _start), 1, 0
.word 0xAA55
