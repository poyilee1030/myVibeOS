/* =============================================================================
 * apic.h — local APIC：每顆 CPU 自己的中斷控制器（Step 40）
 * =============================================================================
 *  每一顆 CPU 裡面都有一個。暫存器在實體位址 0xFEE00000 那一頁：同一個位址，每顆讀到的是自己的那一個。
 *  Step 40 用到兩件事：問「我是哪一顆」，和送中斷給另一顆（IPI）。Step 42 起收中斷：自己的計時器，和別顆送來的。
 * ========================================================================== */
#ifndef APIC_H
#define APIC_H

/* 走 local APIC 進來的中斷用這三個向量（8259 用的是 32–47）*/
#define VEC_TICK     0x40             /* 自己的計時器 */
#define VEC_KICK     0x41             /* 別顆送來的：有事做了 */
#define VEC_SPURIOUS 0xFF             /* 假的：不用理，也不能送 EOI */

#ifndef __ASSEMBLER__
#include "types.h"

#define IPI_INIT     0x4500u          /* 回到剛通電的樣子，等 STARTUP */
#define IPI_VECTOR   0x4000u          /* 一般的中斷：低 8 位元是向量。bit 14 除了一種 INIT 之外都要是 1 */
#define IPI_STARTUP  0x4600u          /* 低 8 位元是頁號：從實體位址 頁號 × 4096 開始跑（real mode）*/

int      lapic_map(uint32_t phys);                    /* 映射那一頁；0，沒頁框 -1 */
void     lapic_on(void);                              /* 開始收中斷（每顆自己呼叫；第 0 顆的 LINT0 不動）*/
uint32_t lapic_timer(void);                           /* 和 PIT 一樣快地送 VEC_TICK。先量它跑多快（約 0.1 秒，PIT 要在走）；回傳一個 tick 它數多少 */
void     lapic_eoi(void);
uint8_t  lapic_id(void);                              /* 執行這一行的這顆 CPU 的 APIC ID */
void     lapic_ipi(uint8_t apic_id, uint32_t what);   /* 送一個中斷給 apic_id 那一顆 */
#endif /* __ASSEMBLER__ */

#endif /* APIC_H */
