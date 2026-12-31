/* =============================================================================
 * apic.c — local APIC（Step 40）
 * =============================================================================
 *  沒有去動第一顆 CPU 的 LINT0：BIOS 把它設成「8259 的中斷從這裡進來」，鍵盤、計時器、網卡都靠它。
 * ========================================================================== */

#include "apic.h"
#include "io.h"
#include "paging.h"

#define LAPIC_VIRT   0xFEE00000u
#define REG_ID       0x020            /* bit 31–24 = APIC ID */
#define REG_ICR_LOW  0x300            /* 寫這一個就送出去 */
#define REG_ICR_HIGH 0x310            /* bit 31–24 = 收件人的 APIC ID */
#define ICR_PENDING  0x1000u          /* 還沒送出去 */

static volatile uint32_t *reg(uint32_t off) {
    return (volatile uint32_t *)(LAPIC_VIRT + off);
}

int lapic_map(uint32_t phys) {
    return map_page(LAPIC_VIRT, phys, PG_WRITE | PG_NOCACHE);   /* 裝置的暫存器：不能快取 */
}

uint8_t lapic_id(void) {
    return (uint8_t)(*reg(REG_ID) >> 24);
}

void lapic_ipi(uint8_t apic_id, uint32_t what) {
    uint32_t flags = irq_save();                      /* 收件人與內容分兩次寫，中間不能插進另一個 IPI */
    *reg(REG_ICR_HIGH) = (uint32_t)apic_id << 24;
    *reg(REG_ICR_LOW) = what;
    for (int i = 0; i < 1000000 && (*reg(REG_ICR_LOW) & ICR_PENDING); i++) {   /* 送不出去就算了：呼叫者等不到回答，自己會放棄 */
        __asm__ volatile ("pause");
    }
    irq_restore(flags);
}
