/* =============================================================================
 * irq.c — 硬體中斷的 C 端分派（Step 7）
 * =============================================================================
 *
 * 【與 isr.c 的分工】同一套堆疊框架、兩個世界：
 *  - isr.c：CPU 例外 0~31。「程式出事」，處理策略是 trap 返回 / fault 停機。
 *  - irq.c：硬體中斷 32~47。「裝置有事」，處理策略是查表分派 + 送 EOI，
 *    處理完一定返回——被打斷的程式是無辜的，要若無其事地繼續跑。
 *
 * 【分派表】handlers[16] 一條 IRQ 線一格。裝置驅動（PIT、鍵盤…）呼叫
 *  irq_set_handler() 把自己掛上來；沒人掛的線保持遮罩，根本不會進來。
 * ========================================================================== */

#include "irq.h"
#include "idt.h"
#include "pic.h"

/* isr_stubs.S 匯出的表：16 個 IRQ stub 的位址（做法同 isr_stub_table）*/
extern uint32_t irq_stub_table[16];

static irq_handler_t handlers[16];   /* .bss，開機清零 = 全部未註冊 */

void irq_install(void) {
    pic_remap();     /* IRQ 0~15 → 向量 32~47，並全部遮罩 */
    for (int i = 0; i < 16; i++) {
        idt_set_gate((uint8_t)(PIC_IRQ_BASE + i), irq_stub_table[i]);
    }
}

/* 註冊即開線：填好 handler「之後」才打開遮罩，順序反了會有一小段
 * 「中斷進得來、卻沒人接」的窗口。傳 NULL = 解除註冊：順序整個反過來，
 * 先關遮罩再清表——讓「開著的線」永遠有人接。 */
void irq_set_handler(uint8_t irq, irq_handler_t h) {
    irq &= 15;
    if (!h) {
        pic_set_mask(irq);
        handlers[irq] = h;
        return;
    }
    handlers[irq] = h;
    pic_clear_mask(irq);
}

/* -----------------------------------------------------------------------------
 * irq_handler：所有硬體中斷的共同 C 入口（由 irq_common 呼叫）
 * --------------------------------------------------------------------------- */
void irq_handler(struct regs *r);   /* 給 -Wmissing-prototypes 類警告一個交代 */

void irq_handler(struct regs *r) {
    uint8_t irq = (uint8_t)(r->int_no - PIC_IRQ_BASE);

    if (handlers[irq & 15]) {
        handlers[irq & 15](r);
    }

    /* EOI 統一在這裡送，裝置 handler 不必自己記得。順序上「先處理、後 EOI」：
     * 這段期間 CPU 的 IF=0（interrupt gate 進門自動關），不怕同線重入。
     *
     * ⚠ spurious IRQ（IRQ7/15 的幽靈中斷）暫未處理：它進來時 handler 是
     * NULL 會被跳過，但這裡照樣送出 non-specific EOI——真硬體上可能誤清
     * 另一條真正服務中的 in-service bit。QEMU 不會產生；真硬體上開了 IRQ1 就可能遇到（ROADMAP 待辦）；開更多
     * 線時，IRQ7/15 要先讀 ISR 暫存器（OCW3 0x0B）確認不是幽靈才送 EOI。 */
    pic_send_eoi(irq);
}
