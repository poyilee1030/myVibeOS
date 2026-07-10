/* =============================================================================
 * pic.h — 8259 PIC（Programmable Interrupt Controller）的公開介面
 * =============================================================================
 *  PIC 是 CPU 與硬體之間的「中斷總機」：鍵盤、計時器等裝置的 IRQ 線都接在
 *  它身上，由它排優先權、轉成向量編號送進 CPU。這個模組負責：
 *    1. remap——把 IRQ 0~15 從預設向量 8~15（與 CPU 例外相撞！）搬到 32~47
 *    2. EOI——通知 PIC「這個中斷處理完了，可以送下一個」
 *    3. 遮罩——控制哪幾條 IRQ 線開著
 * ========================================================================== */
#ifndef PIC_H
#define PIC_H

#include "types.h"

#define PIC_IRQ_BASE  32   /* remap 後 IRQ0 的向量；IRQ n → 向量 32+n */

void pic_remap(void);                /* IRQ 0~15 → 向量 32~47，並全部遮罩 */
void pic_send_eoi(uint8_t irq);      /* 送 EOI；irq >= 8 時主從兩顆都要送 */
void pic_clear_mask(uint8_t irq);    /* 打開一條 IRQ 線（從 PIC 的線會連 IRQ2 一起開）*/
void pic_set_mask(uint8_t irq);      /* 關掉一條 IRQ 線 */

#endif /* PIC_H */
