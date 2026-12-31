/* =============================================================================
 * idt.h — IDT（Interrupt Descriptor Table）的公開介面
 * =============================================================================
 *  IDT 是一張 256 格的表：CPU 遇到「第 n 號中斷/例外」時，就到第 n 格
 *  查出處理函式在哪裡、用什麼權限跳過去。這個模組負責建表、填格子、
 *  用 lidt 告訴 CPU 表在哪。
 * ========================================================================== */
#ifndef IDT_H
#define IDT_H

#include "types.h"

void idt_load(void);                              /* 讓這顆 CPU 用這份表（每顆都要，Step 40）*/
void idt_init(void);                              /* 清空 256 格 + lidt 載入 */
void idt_set_gate(uint8_t n, uint32_t handler);   /* 第 n 格指向 handler（ring0 中斷門）*/
void idt_set_gate_user(uint8_t n, uint32_t handler); /* 同上，但 DPL 3：ring 3 的 int n 可以用（Step 15）*/

#endif /* IDT_H */
