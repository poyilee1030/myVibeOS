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

#define PIC_IRQ_BASE  32   /* remap 後 IRQ0 的向量；IRQ n → 向量 32+n */
#define PIC_CASCADE_IRQ 2  /* 從 PIC 掛在主 PIC 的 IRQ2 線上 */

/* isr_stubs.S 也 #include 這個檔拿 PIC_IRQ_BASE——stub 推的向量編號與
 * C 這邊減掉的基底必須是同一份常數。組譯器看不懂 C 的 typedef 與函式
 * 宣告，所以 C 專屬的部分用 __ASSEMBLER__ 圍起來（cpp 處理 .S 檔時會
 * 自動定義這個巨集）。 */
#ifndef __ASSEMBLER__

#include "types.h"

void pic_remap(void);                /* IRQ 0~15 → 向量 32~47，並全部遮罩 */
void pic_send_eoi(uint8_t irq);      /* 送 EOI；irq >= 8 時主從兩顆都要送 */
void pic_send_eoi_specific(uint8_t irq); /* 只清主 PIC 第 irq（0~7）條線的 in-service 位 */
void pic_clear_mask(uint8_t irq);    /* 打開一條 IRQ 線（從 PIC 的線會連 IRQ2 一起開）*/
void pic_set_mask(uint8_t irq);      /* 關掉一條 IRQ 線 */
uint16_t pic_read_isr(void);         /* 兩顆 PIC 的 ISR：低 8 位 = 主（IRQ 0~7）、高 8 位 = 從（IRQ 8~15）*/

#endif /* __ASSEMBLER__ */
#endif /* PIC_H */
