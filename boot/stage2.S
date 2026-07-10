/* =============================================================================
 * stage2.S — Stage 2 trampoline（Step 4：設好環境，跳進 C kernel）
 * =============================================================================
 *
 * 【這個檔在 Step 4 的角色】
 *  Step 3 它負責「real mode → 32-bit protected mode」的切換。
 *  Step 4 在切換成功之後，再多做三件「把棒子交給 C」的準備工作：
 *    ① 設好 32-bit 堆疊（C 的函式呼叫、區域變數都靠堆疊）
 *    ② 清空 .bss（C 假設未初始化的全域變數一開始是 0；裸機沒人幫我們清）
 *    ③ 用 cdecl 呼叫慣例 `call kernel_main`，把控制權交給 C
 *
 * 【它跟 kernel 怎麼變成一塊？】
 *  本檔(stage2.o) 與 kernel.c(kernel.o) 由同一個 linker script(stage2.ld) 連結成
 *  一個 binary：stage2 的進入點放最前面(0x7E00)，C kernel 緊接在後。Stage 1 用
 *  int 0x13 把這整塊一次載入，所以不需要分開載入、也不必手動算 kernel 的位址——
 *  linker 會自動接好，`call kernel_main` 的位址由 linker 解析。
 *
 * 【載入與連結位址】（同前）
 *  Stage 1 把本檔讀到實體位址 0x7E00 再 ljmp 跳進來；本檔連結在 0x7E00。
 * =============================================================================
 */

/* GDT 裡每個描述符 8 bytes；「選擇子」就是描述符在表中的 byte 位移。 */
.set CODE_SEL, 0x08
.set DATA_SEL, 0x10

/* 進入點放進專屬 section .text.boot；stage2.ld 會把它排在最前面，
 * 確保 _stage2 剛好落在 0x7E00（Stage 1 ljmp 的目標）。 */
.section .text.boot
.code16
.global _stage2

/* -----------------------------------------------------------------------------
 * _stage2：Stage 1 用 ljmp 跳進來的進入點（0x7E00，仍是 16-bit Real Mode）
 * --------------------------------------------------------------------------- */
_stage2:
    movw    $msg_rm, %si
    call    rm_print            /* 最後一則 real-mode 訊息（之後就不能用 int 0x10 了） */

    call    enable_a20          /* ① 開 A20 線 */

    cli                         /* 切換期間關中斷：還沒有 IDT，來中斷會直接當機 */
    lgdt    gdt_descriptor      /* ② 載入 GDT */

    movl    %cr0, %eax          /* ③ 設 CR0.PE 進入 protected mode */
    orl     $0x1, %eax
    movl    %eax, %cr0

    ljmp    $CODE_SEL, $protected_mode_entry   /* far jump：清 pipeline、換 32-bit CS */

/* -----------------------------------------------------------------------------
 * enable_a20：用 Fast A20 Gate (port 0x92) 打開 A20 線（細節見 docs/step3-detail.html）
 * --------------------------------------------------------------------------- */
enable_a20:
    inb     $0x92, %al
    testb   $0x02, %al
    jnz     1f                  /* 已開就跳過 */
    orb     $0x02, %al          /* bit1=1 開 A20 */
    andb    $0xFE, %al          /* bit0=0 避免觸發 fast reset */
    outb    %al, $0x92
1:
    ret

/* -----------------------------------------------------------------------------
 * rm_print：Real Mode 下用 BIOS int 0x10 印出 [DS:SI] 字串
 *   1:/2: 是 GAS 數字區域標籤：1b=往後、2f=往前。
 * --------------------------------------------------------------------------- */
rm_print:
    pusha
1:  lodsb
    testb   %al, %al
    jz      2f
    movb    $0x0E, %ah
    movw    $0x0007, %bx
    int     $0x10
    jmp     1b
2:  popa
    ret

/* =============================================================================
 * 32-bit Protected Mode 程式碼
 * ========================================================================== */
.code32
protected_mode_entry:
    /* far jump 只換了 CS；其餘段暫存器要全部重設成資料區段選擇子 */
    movw    $DATA_SEL, %ax
    movw    %ax, %ds
    movw    %ax, %es
    movw    %ax, %fs
    movw    %ax, %gs
    movw    %ax, %ss
    movl    $0x90000, %esp      /* ① 設 32-bit 堆疊（往低位址長，0x90000 以下都可用） */

    /* 證明已進入 protected mode：把 [PM] 寫到 VGA 第 1 列 + 序列埠 */
    movl    $msg_pm, %esi
    movl    $0xB8000, %edi
1:
    movb    (%esi), %al
    testb   %al, %al
    jz      2f
    movb    %al, (%edi)
    movb    $0x0F, 1(%edi)
    addl    $2, %edi
    movw    $0x3F8, %dx
    outb    %al, %dx
    incl    %esi
    jmp     1b
2:

    /* ② 清空 .bss：C 假設未初始化的全域變數一開始是 0，裸機要自己清。
     *    __bss_start / __bss_end 這兩個邊界符號由 stage2.ld 定義。 */
    cld                         /* rep stosb 往「位址遞增」方向寫，需 DF=0 */
    movl    $__bss_start, %edi
    movl    $__bss_end, %ecx
    subl    %edi, %ecx          /* ecx = bss 的 byte 數 */
    xorl    %eax, %eax
    rep     stosb               /* 把 [edi..edi+ecx) 全部寫 0 */

    /* ③ 把棒子交給 C（cdecl：無參數，直接 call；返回值忽略）。 */
    call    kernel_main

    /* kernel_main 返回的話（這一步它不會），就停在這裡。 */
    cli
3:  hlt
    jmp     3b

/* -----------------------------------------------------------------------------
 * GDT：三個 flat 描述符（null / code / data）。descriptor bit 佈局見 docs/step3-detail.html。
 * --------------------------------------------------------------------------- */
.align 8
gdt_start:
gdt_null:
    .quad 0
gdt_code:                       /* 0x08：code，base=0、limit=4GB */
    .word 0xFFFF
    .word 0x0000
    .byte 0x00
    .byte 0x9A                  /* P=1,DPL=0,S=1,type=1010(可執行/可讀) */
    .byte 0xCF                  /* G=1(4KB),D=1(32-bit),limit[19:16]=0xF */
    .byte 0x00
gdt_data:                       /* 0x10：data，base=0、limit=4GB */
    .word 0xFFFF
    .word 0x0000
    .byte 0x00
    .byte 0x92                  /* P=1,DPL=0,S=1,type=0010(可讀寫) */
    .byte 0xCF
    .byte 0x00
gdt_end:

gdt_descriptor:
    .word gdt_end - gdt_start - 1   /* limit = 表大小 - 1 */
    .long gdt_start                 /* base  = GDT 線性位址（連結在 0x7E00 之上） */

/* -----------------------------------------------------------------------------
 * 字串資料
 * --------------------------------------------------------------------------- */
msg_rm:
    .asciz "Stage2 (real mode): enabling A20, loading GDT, entering protected mode...\r\n"
msg_pm:
    .asciz "[PM] 32-bit protected mode active!\r\n"
