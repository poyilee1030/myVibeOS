/* =============================================================================
 * apic.h — local APIC：每顆 CPU 自己的中斷控制器（Step 40）
 * =============================================================================
 *  每一顆 CPU 裡面都有一個。暫存器在實體位址 0xFEE00000 那一頁：同一個位址，每顆讀到的是自己的那一個。
 *  這一步用到兩件事：問「我是哪一顆」，和送中斷給另一顆（IPI）。
 * ========================================================================== */
#ifndef APIC_H
#define APIC_H

#include "types.h"

#define IPI_INIT     0x4500u          /* 回到剛通電的樣子，等 STARTUP */
#define IPI_STARTUP  0x4600u          /* 低 8 位元是頁號：從實體位址 頁號 × 4096 開始跑（real mode）*/

int      lapic_map(uint32_t phys);                    /* 映射那一頁；0，沒頁框 -1 */
uint8_t  lapic_id(void);                              /* 執行這一行的這顆 CPU 的 APIC ID */
void     lapic_ipi(uint8_t apic_id, uint32_t what);   /* 送一個中斷給 apic_id 那一顆 */

#endif /* APIC_H */
