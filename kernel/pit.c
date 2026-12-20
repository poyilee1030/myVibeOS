/* =============================================================================
 * pit.c — 8254 PIT 計時器（Step 7）
 * =============================================================================
 *
 * 【原理】PIT 裡有一顆固定 1193182 Hz 的震盪器（≈1.19 MHz，是 IBM PC 從
 *  NTSC 電視晶體 14.31818 MHz ÷ 12 省成本省出來的怪數字）。channel 0 從
 *  reload 值往下數，數到 0 → 對 IRQ0 發一次中斷 → 重新載入再數。所以：
 *
 *      divisor = 1193182 / 目標頻率
 *      例：100 Hz → divisor = 11931（實際 ≈ 100.007 Hz，教學用途夠準）
 *
 * 【怎麼設】command port 0x43 送一個設定 byte，再對 channel 0 的 data port
 *  0x40 送 16-bit divisor——「先低 byte、後高 byte」，順序寫反頻率就全錯。
 *
 *  command 0x34 = 00 11 010 0：
 *      bits 7-6 = 00   選 channel 0（接 IRQ0 的那條）
 *      bits 5-4 = 11   存取模式：lobyte 之後接 hibyte
 *      bits 3-1 = 010  mode 2（rate generator：週期性中斷的標準模式）
 *      bit  0   = 0    二進位計數（不是 BCD）
 * ========================================================================== */

#include "pit.h"
#include "task.h"
#include "irq.h"
#include "io.h"

#define PIT_BASE_HZ  1193182u
#define PIT_CH0_DATA 0x40      /* channel 0 資料 port（reload 值由此送入）*/
#define PIT_CMD      0x43      /* command port（唯寫）*/
#define PIT_SET_CH0  0x34      /* channel 0、lo/hi byte、mode 2、binary */

/* tick 計數器。volatile 必加：這個值是「中斷 handler 在改、主迴圈在讀」，
 * 沒有 volatile 的話 -O2 會把主迴圈裡的讀取快取進暫存器，
 * 迴圈就永遠看不到新值（等一個永遠不會變的數）。 */
static volatile uint32_t ticks;

/* IRQ0 handler：一次 tick 加一。中斷處理裡只做最少的事——
 * 印字、算 uptime 這類慢工作留給主迴圈（Step 8 鍵盤也是同一原則）。 */
static void pit_irq0(struct regs *r) {
    (void)r;
    ticks++;
    sched_tick();                   /* Step 13：扣目前 task 的時間片（換 task 由 irq_handler 在 EOI 之後做）*/
}

uint32_t pit_ticks(void) {
    return ticks;
}

void pit_init(uint32_t hz) {
    /* divisor 是 16-bit，0 有特殊意義（= 65536，最慢 ≈ 18.2 Hz，正是 DOS
     * 時代著名的 18.2 ticks/s）。所以能要求的頻率大約是 19 Hz ~ 1193182 Hz，
     * 超出範圍就 clamp 到極限——若默默截斷成低 16 bit，會設出一個
     * 完全錯誤又不報錯的頻率（hz=0 更會直接除以零）。 */
    uint32_t divisor = (hz != 0) ? (PIT_BASE_HZ / hz) : 65536u;
    if (divisor > 65536u) {
        divisor = 65536u;           /* hz < 19：clamp 到最慢（送 0 = 65536）*/
    } else if (divisor == 0) {
        divisor = 1;                /* hz > 基頻：clamp 到最快（= 1193182 Hz）*/
    }

    outb(PIT_CMD, PIT_SET_CH0);
    outb(PIT_CH0_DATA, (uint8_t)(divisor & 0xFF));          /* 先低 byte */
    outb(PIT_CH0_DATA, (uint8_t)((divisor >> 8) & 0xFF));   /* 後高 byte */

    irq_set_handler(0, pit_irq0);   /* 掛上 IRQ0 並打開遮罩 */
}
