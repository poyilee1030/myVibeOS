/* =============================================================================
 * isr_stubs.S — CPU 例外（Step 6）與硬體中斷 IRQ（Step 7）的組語 stub
 * =============================================================================
 *
 * 【為什麼一定要有組語 stub？C 不能直接當中斷處理函式嗎？】
 *  不行，有三個 C 做不到的硬需求：
 *    1. 返回必須用 iret（把 CPU 推的 eip/cs/eflags 一次彈回去）；
 *       C 函式結尾是 ret，只彈 eip → 堆疊立刻歪掉。
 *    2. 中斷可能在「任何一條指令之間」發生，所有暫存器都必須原封不動地
 *       保存/還原；C 只保證保住 callee-saved 那幾個。
 *    3. 例外分兩種堆疊長相：8/10/11/12/13/14/17 號 CPU 會多 push 一個
 *       error code，其他不會。不先把兩種「補齊成同一種」，C 那邊沒辦法
 *       用同一個結構去讀。
 *
 * 【stub 的統一手法】
 *  - 沒有 error code 的例外：push 一個假的 0 佔位 → 兩種堆疊從此長一樣。
 *  - 再 push 自己的向量編號（C 靠它知道「是誰來了」）。
 *  - 跳到共同的 isr_common：存暫存器 → 切 kernel 資料段 → call C → 還原 → iret。
 *
 * 【進 isr_common 之後，堆疊由高位址往低位址長這樣】（與 isr.h 的 struct regs 對應）
 *      ss       ← 只有從 ring 3 進來時 CPU 才推這兩格（先換到 TSS 的 ss0:esp0，Step 14）
 *      useresp
 *      eflags   ← CPU 自動推
 *      cs
 *      eip
 *      err_code ← CPU 推（或 stub 補 0）
 *      int_no   ← stub 推
 *      eax ecx edx ebx esp ebp esi edi   ← pusha（esp 是 pusha 前的值）
 *      ds es fs gs                        ← 逐一 push
 *      ↑ 此時的 esp 就是 struct regs* ——直接當參數丟給 C。
 * =============================================================================
 */

#include "apic.h"
#include "pic.h"                /* PIC_IRQ_BASE：與 C 端共用同一份向量基底 */

.set DATA_SEL, 0x10             /* GDT kernel data 段選擇子（見 boot/stage2.S）*/

/* --- 兩個產生 stub 的巨集：一個給「CPU 不推 error code」的例外用（自己補 0），
 *     一個給「CPU 會推 error code」的例外用。 --- */
.macro ISR_NOERR n
    .global isr\n
isr\n:
    pushl   $0                  /* 補一個假 error code，讓堆疊框架統一 */
    pushl   $\n                 /* 向量編號 */
    jmp     isr_common
.endm

.macro ISR_ERR n
    .global isr\n
isr\n:                          /* CPU 已經替我們推了 error code */
    pushl   $\n                 /* 向量編號 */
    jmp     isr_common
.endm

/* --- 32 個 CPU 例外（0~31）。哪些有 error code 是 Intel 手冊規定死的：
 *     8(#DF)、10(#TS)、11(#NP)、12(#SS)、13(#GP)、14(#PF)、17(#AC)。 --- */
ISR_NOERR  0    /* #DE  除以零 */
ISR_NOERR  1    /* #DB  除錯 */
ISR_NOERR  2    /*      NMI 不可遮罩中斷 */
ISR_NOERR  3    /* #BP  中斷點（int $3）—— trap，可以繼續執行 */
ISR_NOERR  4    /* #OF  溢位（into）—— trap */
ISR_NOERR  5    /* #BR  BOUND 範圍檢查失敗 */
ISR_NOERR  6    /* #UD  無效指令 */
ISR_NOERR  7    /* #NM  FPU 不可用 */
ISR_ERR    8    /* #DF  double fault（error code 恆為 0）*/
ISR_NOERR  9    /*      協同處理器區段跨越（386 之後不用）*/
ISR_ERR   10    /* #TS  無效 TSS */
ISR_ERR   11    /* #NP  區段不存在 */
ISR_ERR   12    /* #SS  堆疊區段錯誤 */
ISR_ERR   13    /* #GP  一般保護錯誤 */
ISR_ERR   14    /* #PF  page fault（Step 10 分頁時的主角）*/
ISR_NOERR 15    /*      保留 */
ISR_NOERR 16    /* #MF  x87 浮點錯誤 */
ISR_ERR   17    /* #AC  對齊檢查 */
ISR_NOERR 18    /* #MC  machine check */
ISR_NOERR 19    /* #XM  SIMD 浮點錯誤 */
ISR_NOERR 20    /* #VE  虛擬化例外 */
ISR_NOERR 21    /* #CP（只有開 CET 才有 error code，我們不開）*/
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_NOERR 29
ISR_NOERR 30
ISR_NOERR 31

/* -----------------------------------------------------------------------------
 * 16 條硬體中斷線（IRQ 0~15）的 stub（Step 7）
 *   PIC remap 後 IRQ n 走「向量 32+n」。IRQ 一律沒有 error code，
 *   所以框架手法與 ISR_NOERR 完全相同：補 0、推向量、跳共同流程。
 *   差別只有一個——匯流到 irq_common，改呼叫 C 的 irq_handler
 *  （例外要判 trap/fault，硬體中斷要查分派表 + 送 EOI，兩套邏輯分開）。
 * --------------------------------------------------------------------------- */
.macro IRQ n
    .global irq\n
irq\n:
    pushl   $0                  /* IRQ 沒有 error code，補 0 統一堆疊框架 */
    pushl   $(PIC_IRQ_BASE + \n)   /* 向量編號 = remap 基底 32 + 線號（pic.h）*/
    jmp     irq_common
.endm

IRQ  0      /* PIT 計時器（本步的主角）*/
IRQ  1      /* PS/2 鍵盤（Step 8 的主角）*/
IRQ  2      /* cascade：從 PIC 接在這條線上，本身不會發中斷 */
IRQ  3      /* COM2 */
IRQ  4      /* COM1 */
IRQ  5
IRQ  6      /* 軟碟 */
IRQ  7      /* LPT1（spurious IRQ 也走這條）*/
IRQ  8      /* RTC 即時鐘 */
IRQ  9
IRQ 10
IRQ 11
IRQ 12      /* PS/2 滑鼠 */
IRQ 13      /* FPU */
IRQ 14      /* 主 ATA */
IRQ 15      /* 次 ATA（spurious IRQ 也走這條）*/

/* -----------------------------------------------------------------------------
 * 共同流程：「存暫存器 → 切 kernel 資料段 → cld → call C → 逆序還原 → iret」
 *   例外與 IRQ 的這段一模一樣，只差要呼叫哪個 C 函式，
 *   所以寫成巨集生兩份：isr_common → isr_handler、irq_common → irq_handler。
 * --------------------------------------------------------------------------- */
.macro INT_COMMON label, c_handler
\label:
    pusha                       /* 存 8 個通用暫存器（eax~edi）*/
    push    %ds                 /* 段暫存器也要存：中斷打斷的程式碼 */
    push    %es                 /*   將來可能跑在別的資料段（user mode）*/
    push    %fs
    push    %gs

    movw    $DATA_SEL, %ax      /* 切到 kernel 資料段，C 程式碼才能正常讀寫資料 */
    movw    %ax, %ds
    movw    %ax, %es
    movw    %ax, %fs
    movw    %ax, %gs

    /* System V ABI 規定：進入任何 C 函式時方向旗標 DF 必須為 0（字串指令往
     * 位址遞增方向走）。gcc -O2 會放心地用 rep movs/stos 展開結構複製，
     * 而中斷可能落在被打斷程式「std 之後、cld 之前」的任何一條指令上——
     * 若不清 DF 就 call C，rep 會反向寫記憶體，造成極難追查的資料損毀。
     * 被打斷程式的 DF 不必手動救回：它存在 CPU 推的 eflags 裡，iret 會還原。 */
    cld

    movl    %esp, %eax          /* 此刻 esp 指向框架最低處 = struct regs 的起點 */
    pushl   %eax                /* cdecl：參數（regs*）推上堆疊 */
    call    klock_enter         /* Step 41：從 ring 3 進來的（或把 hlt 叫醒的）先拿大鎖 */
    movl    %esp, %eax
    addl    $4, %eax
    movl    %eax, (%esp)        /* 參數的那一格被呼叫的函式可以改掉，所以重放一次 */
    call    \c_handler          /* → C 的世界（isr.c 或 irq.c）*/
    addl    $4, %esp            /* 丟掉參數 */

    .global \label\()_return
\label\()_return:              /* Step 26：fork 的子行程第一次被換進來就從 syscall_common_return 開始：esp 指著 struct regs */
    pushl   %esp                /* 推進去的是推之前的 esp = regs* */
    call    klock_exit          /* Step 41：回 ring 3 之前放掉大鎖。放在標籤後面：fork 的子行程第一次也走這裡 */
    addl    $4, %esp
    pop     %gs                 /* 以下嚴格逆序還原 */
    pop     %fs
    pop     %es
    pop     %ds
    popa
    addl    $8, %esp            /* 丟掉 int_no + err_code（stub/CPU 推的）*/
    iret                        /* 彈回 eip/cs/eflags——不是 ret！ */
.endm

INT_COMMON isr_common, isr_handler      /* CPU 例外 0~31 → kernel/isr.c */
INT_COMMON irq_common, irq_handler      /* 硬體中斷 32~47 → kernel/irq.c */
INT_COMMON syscall_common, syscall_handler  /* int 0x80 → kernel/syscall.c（Step 15）*/
INT_COMMON lapic_common, lapic_handler  /* local APIC 的計時器與 IPI → kernel/smp.c（Step 42）*/

/* local APIC 的中斷（Step 42）：同樣補 0、推向量 */
.global lapic_tick_stub, lapic_kick_stub, lapic_spurious_stub
lapic_tick_stub:
    pushl   $0
    pushl   $VEC_TICK
    jmp     lapic_common
lapic_kick_stub:
    pushl   $0
    pushl   $VEC_KICK
    jmp     lapic_common
lapic_spurious_stub:            /* 假的中斷：不能送 EOI，什麼都不做 */
    iret

/* -----------------------------------------------------------------------------
 * system call 的 stub（Step 15）：和 IRQ 一樣補 0、推向量，匯流到 syscall_common。
 *  C 那邊把回傳值寫進 regs->eax，syscall_common 的 popa 把它還原進 eax，iret 回 ring 3。
 * --------------------------------------------------------------------------- */
.global syscall_stub
syscall_stub:
    pushl   $0
    pushl   $0x80
    jmp     syscall_common

/* fork 的子行程第一次被換進來（Step 43）：先做完 schedule 的後半段，esp 還是指著 struct regs */
.global fork_return
fork_return:
    call    task_fork_started
    jmp     syscall_common_return

/* -----------------------------------------------------------------------------
 * cpu_idle（Step 41）：沒事做的 CPU。放掉大鎖才 hlt，不然別顆永遠進不了 kernel。
 *  把它叫醒的中斷，回來的位址一定是 cpu_idle_wake；klock_enter 靠這個位址認出「它沒有拿著」。
 *  sti 要到下一條指令之後才生效，所以 sti 與 hlt 之間不會漏掉中斷；cli 之前就算再來一個，位址也還是這裡。
 * --------------------------------------------------------------------------- */
.global cpu_idle, cpu_idle_wake
cpu_idle:
    call    klock_release
    sti
    hlt
cpu_idle_wake:
    cli
    call    klock_acquire
    ret

/* -----------------------------------------------------------------------------
 * stub 位址表：C 那邊直接迴圈讀表填 IDT，免得寫幾十行 extern 宣告。
 * --------------------------------------------------------------------------- */
.global isr_stub_table
.align 4
isr_stub_table:
.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    .long isr\n
.endr

.global irq_stub_table
.align 4
irq_stub_table:
.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
    .long irq\n
.endr
