/* =============================================================================
 * apic.c — local APIC（Step 40）
 * =============================================================================
 *  沒有去動第一顆 CPU 的 LINT0：BIOS 把它設成「8259 的中斷從這裡進來」，鍵盤、計時器、網卡都靠它。
 * ========================================================================== */

#include "apic.h"
#include "io.h"
#include "smp.h"
#include "paging.h"
#include "pit.h"

#define LAPIC_VIRT   0xFEE00000u
#define REG_ID       0x020            /* bit 31–24 = APIC ID */
#define REG_EOI      0x0B0            /* 寫 0：這個中斷處理完了 */
#define REG_SVR      0x0F0            /* bit 8 = 開始收中斷；低 8 位元 = 假中斷的向量 */
#define REG_LVT_TIMER 0x320           /* 計時器：向量、要不要送、要不要重來 */
#define REG_TIMER_INIT 0x380          /* 從多少往下數；寫了就開始 */
#define REG_TIMER_NOW  0x390
#define REG_TIMER_DIV  0x3E0
#define SVR_ON       0x100u
#define LVT_MASKED   0x10000u
#define LVT_PERIODIC 0x20000u
#define DIV_16       0x3u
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

/* 第 0 顆的 bit 8 由 BIOS 決定：開著的話，8259 的中斷是從它的 LINT0 進來的；關著的話，8259 直接接到 CPU，
 *  這時打開它，LINT0 還遮著，鍵盤與計時器就都進不來了。所以第 0 顆不去開：關著時只是收不到 VEC_KICK，下一個 tick 也會看到 */
void lapic_on(void) {
    uint32_t on = cpu_id() ? SVR_ON : *reg(REG_SVR) & SVR_ON;
    *reg(REG_SVR) = on | VEC_SPURIOUS;
}

/* 等 PIT 走到下一步，那一刻的計時器是多少；*tick 是走到第幾步。讀數字的前後那一步又走了，就不知道讀的是什麼時候：重來。
 *  QEMU 的主機很忙時，這一顆可能在任何兩條指令之間停上幾十 ms */
static uint32_t at_tick(uint32_t *tick) {
    uint32_t now;
    do {
        uint32_t t = pit_ticks();
        while (pit_ticks() == t) {
            __asm__ volatile ("pause");
        }
        *tick = pit_ticks();
        now = *reg(REG_TIMER_NOW);
    } while (pit_ticks() != *tick);
    return now;
}

/* lapic_timer：它數得多快每台機器不一樣，手冊沒有寫。讓它從最大的數往下數，等 PIT 走大約 10 個 tick，看它數了多少 */
uint32_t lapic_timer(void) {
    uint32_t t0, t1;
    *reg(REG_TIMER_DIV) = DIV_16;
    *reg(REG_LVT_TIMER) = LVT_MASKED | VEC_TICK;
    *reg(REG_TIMER_INIT) = 0xFFFFFFFFu;
    uint32_t from = at_tick(&t0), to;
    do {
        to = at_tick(&t1);
    } while (t1 - t0 < 10);
    uint32_t each = (from - to) / (t1 - t0);
    *reg(REG_LVT_TIMER) = LVT_PERIODIC | VEC_TICK;
    *reg(REG_TIMER_INIT) = each;
    return each;
}

void lapic_eoi(void) {
    *reg(REG_EOI) = 0;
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
