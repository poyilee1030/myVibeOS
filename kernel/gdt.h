/* =============================================================================
 * gdt.h — kernel 自己的 GDT 與 TSS（Step 14：user mode）
 * =============================================================================
 *  Step 3 在 stage2.S 建的 GDT 只有 null / code / data 三格，全是 DPL=0。要跑 ring 3 的程式，
 *  需要 DPL=3 的 code 與 data 描述符，還要一個 TSS 告訴 CPU「從 ring 3 進 kernel 時用哪一塊堆疊」。
 *
 *  selector = 索引 × 8 + RPL（低 2 位）。user 的 selector 把 RPL 設成 3：
 *      0x08 kernel code   0x10 kernel data   0x1B user code（0x18|3）   0x23 user data（0x20|3）   0x28 TSS
 *  Step 40：每顆 CPU 一個 TSS，第 n 顆是 0x28 + 8n。
 * ========================================================================== */
#ifndef GDT_H
#define GDT_H

#include "types.h"

#define KERNEL_CS  0x08
#define KERNEL_DS  0x10
#define USER_CS    0x1B
#define USER_DS    0x23
#define TSS_SEL    0x28

void gdt_init(void);                 /* 建新的 GDT、lgdt、重載段暫存器、ltr */
void gdt_load(uint32_t cpu, uint32_t esp0);   /* 第 cpu 顆：填好自己那一格 TSS，換上這份 GDT，ltr（Step 40）*/
void tss_set_kernel_stack(uint32_t esp0);   /* 下一次從 ring 3 進 kernel 時，CPU 換到這個堆疊 */

/* enter_user（gdt.c 的組語）：切到 ring 3，從 eip 開始執行，堆疊是 esp。不會返回。 */
void enter_user(uint32_t eip, uint32_t esp) __attribute__((noreturn));

#endif /* GDT_H */
