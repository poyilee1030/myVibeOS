/* =============================================================================
 * pit.h — 8254 PIT（Programmable Interval Timer）計時器的公開介面
 * =============================================================================
 *  PIT 以固定基頻 1193182 Hz 數數，數到 0 就對 IRQ0 發一次中斷。
 *  設好分頻值（divisor）就得到週期性的「系統心跳」（tick）——
 *  這是 kernel 的時間感來源，也是驗證整條中斷鏈（PIC remap + EOI）的
 *  第一個真實硬體中斷。
 * ========================================================================== */
#ifndef PIT_H
#define PIT_H

#include "types.h"

#define PIT_HZ  100               /* kernel 用的 tick 頻率：100 Hz → 一個 tick = 10 ms（Step 12 從 kernel.c 搬來，shell 的 uptime 也要用）*/

void     pit_init(uint32_t hz);   /* 設定 tick 頻率並掛上 IRQ0（要先 irq_install）。
                                   * 硬體極限約 19 Hz ~ 1193182 Hz，超出會 clamp。 */
uint32_t pit_ticks(void);         /* 開機以來累計的 tick 數 */

/* tick 走到 t 了嗎（Step 31）。用相減再看正負，不用 now >= t：tick 是 32-bit，繞回 0 的時候大小關係會反過來 */
static inline int tick_due(uint32_t t) { return (int32_t)(pit_ticks() - t) >= 0; }

/* 至少 ms 毫秒是幾個 tick：無條件進位，再加 1，因為現在這個 tick 已經過了一部分。0 還是 0（Step 32 從 sys_sleep 搬來）*/
static inline uint32_t pit_ms_to_ticks(uint32_t ms) {
    uint32_t per_tick = 1000 / PIT_HZ;
    return ms ? ms / per_tick + (ms % per_tick != 0) + 1 : 0;
}

#endif /* PIT_H */
