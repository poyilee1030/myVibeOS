/* =============================================================================
 * irq.h — 硬體中斷（IRQ）分派層的公開介面
 * =============================================================================
 *  CPU 例外（0~31）走 isr.c；硬體中斷（remap 後的向量 32~47）走這裡。
 *  組語 stub（isr_stubs.S 的 irq0~irq15）沿用 isr_common 的框架手法，
 *  匯流到 irq_common → C 的 irq_handler → 查表分派給註冊的裝置 handler，
 *  最後由這一層統一送 EOI——裝置驅動不必自己記得。
 * ========================================================================== */
#ifndef IRQ_H
#define IRQ_H

#include "types.h"
#include "isr.h"    /* struct regs：IRQ 與例外共用同一種堆疊框架 */

typedef void (*irq_handler_t)(struct regs *r);

void irq_install(void);                            /* remap PIC + 填 IDT 32~47（要先 idt_init）*/
void irq_set_handler(uint8_t irq, irq_handler_t h);/* 註冊第 irq 條線的 handler 並打開遮罩；
                                                    * 傳 NULL = 解除註冊並關閉該線 */

irq_handler_t irq_get_handler(uint8_t irq);        /* 目前掛在第 irq 條線上的 handler（沒有回 NULL）*/
uint32_t irq_spurious_count(uint8_t irq);          /* 第 irq 條線被判定成假中斷（spurious）的次數 */

#endif /* IRQ_H */
