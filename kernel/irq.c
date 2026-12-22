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
#include "task.h"
#include "signal.h"

/* isr_stubs.S 匯出的表：16 個 IRQ stub 的位址（做法同 isr_stub_table）*/
extern uint32_t irq_stub_table[16];

static irq_handler_t handlers[16];   /* .bss，開機清零 = 全部未註冊 */
static uint32_t spurious[16];        /* 每條線被判定成假中斷的次數（只有 7 與 15 會用到）*/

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

uint32_t irq_spurious_count(uint8_t irq) {
    return spurious[irq & 15];
}

irq_handler_t irq_get_handler(uint8_t irq) {
    return handlers[irq & 15];
}

/* -----------------------------------------------------------------------------
 * irq_handler：所有硬體中斷的共同 C 入口（由 irq_common 呼叫）
 * --------------------------------------------------------------------------- */
void irq_handler(struct regs *r);   /* 給 -Wmissing-prototypes 類警告一個交代 */

void irq_handler(struct regs *r) {
    uint8_t irq = (uint8_t)(r->int_no - PIC_IRQ_BASE) & 15;

    /* 假中斷（spurious IRQ）：PIC 拉了 INTR、CPU 來要向量時，那條 IRQ 線上的訊號已經消失
     * （雜訊、裝置太快放掉）。PIC 沒東西可給，只好給「最低優先權的那條線」的向量：
     * 主 PIC 給 IRQ7、從 PIC 給 IRQ15——而且不會把它記進 ISR。所以只有 7 和 15 要查，
     * 查法是讀 ISR：那一位是 0 就是假的。
     *  - 假的 IRQ7：什麼都不送。這時送 non-specific EOI，會清掉 ISR 裡優先權最高的那一位，
     *    也就是另一條「真的還在服務中」的線。
     *  - 假的 IRQ15：從 PIC 不送；但主 PIC 確實把 IRQ2（cascade）交給了 CPU、ISR bit 2 = 1，
     *    要清掉它，只對 IRQ2 送 specific EOI（不用 non-specific，免得清到別條線）。
     *  兩種都不呼叫裝置的 handler：根本沒有裝置要服務。 */
    if (irq == 7 || irq == 15) {
        uint16_t isr = pic_read_isr();
        if (!(isr & (1u << irq))) {
            spurious[irq]++;
            if (irq == 15) {
                pic_send_eoi_specific(PIC_CASCADE_IRQ);
            }
            return;
        }
    }

    if (handlers[irq]) {
        handlers[irq](r);
    }

    /* EOI 統一在這裡送，裝置 handler 不必自己記得。順序上「先處理、後 EOI」：
     * 這段期間 CPU 的 IF=0（interrupt gate 進門自動關），不怕同線重入。 */
    pic_send_eoi(irq);

    /* Step 13：時間片用完就在這裡換 task。一定要在 EOI 之後：換過去的 task 可能要很久才會
     * 回到這一層、走到 iret，若 EOI 還沒送，這段時間 PIC 認為 IRQ0 還在服務中、不再送 tick，
     * 排程就停了。被換下來的 task 的中斷框架留在它自己的堆疊上，換回來時從這裡接著返回、iret。 */
    if (sched_need_resched()) {
        schedule();
    }
    signal_deliver(r);                 /* Step 28：又輪到這個 task 了，回 ring 3 之前看一下有沒有人送 signal 給它 */
}
