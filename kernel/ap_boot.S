/* =============================================================================
 * ap_boot.S — 被叫醒的 CPU 跑的第一段程式（Step 40）
 * =============================================================================
 *  STARTUP 帶來的是一個頁號，CPU 在 real mode 從那一頁的開頭跑起（CS = 頁號 × 256，IP = 0）。
 *  smp.c 先把 ap_start 到 ap_end 這一段複製到 AP_BOOT_ADDR，再送 STARTUP。
 *
 *  這一段連結在 kernel 裡，卻在別的地方執行，所以裡面不能直接用自己的標籤當位址：一律寫成 AT(標籤)。
 *  跳去 kernel 的 C 也不能用 call ap_main：那是「往前跳多少」，搬了家就不對了。先放進暫存器再跳。
 *
 *  Step 1 到 Step 10 走過的路在這裡只剩幾行，因為東西第一顆都準備好了：A20 開了、頁表建好了，
 *  CR3、CR0、堆疊由 smp.c 寫在最後那幾格。
 * ========================================================================== */

#include "layout.h"

#define AT(label) (AP_BOOT_ADDR + (label) - ap_start)

.text
.global ap_start, ap_end, ap_cr3, ap_cr0, ap_stack

.code16
ap_start:
    cli                                 /* 這顆 CPU 還沒有 IDT */
    xorw    %ax, %ax
    movw    %ax, %ds                    /* CS 是頁號 × 256，資料段從 0 算起 */
    lgdtl   AT(ap_gdt_ptr)
    movl    %cr0, %eax
    orb     $1, %al                     /* CR0.PE */
    movl    %eax, %cr0
    ljmpl   $0x08, $AT(ap_32)

.code32
ap_32:
    movw    $0x10, %ax
    movw    %ax, %ds
    movw    %ax, %es
    movw    %ax, %fs
    movw    %ax, %gs
    movw    %ax, %ss
    movl    AT(ap_cr3), %eax
    movl    %eax, %cr3
    movl    AT(ap_cr0), %eax            /* 第一顆的 CR0 整個照抄：PG、WP 打開，CD、NW 是 0（剛醒來時是 1：快取關著）*/
    movl    %eax, %cr0                  /* 這一頁是一對一映射的，所以下一條指令還在 */
    movl    AT(ap_stack), %esp
    movl    $ap_main, %eax
    call    *%eax                       /* smp.c；不會回來 */

.align 8
ap_gdt:                                 /* 只用到 ap_main 換成 kernel 那一份為止 */
    .quad   0
    .quad   0x00CF9A000000FFFF          /* 0x08：code，0–4 GB */
    .quad   0x00CF92000000FFFF          /* 0x10：data */
ap_gdt_ptr:
    .word   . - ap_gdt - 1
    .long   AT(ap_gdt)
.align 4
ap_cr3:     .long 0
ap_cr0:     .long 0
ap_stack:   .long 0
ap_end:
