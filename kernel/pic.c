/* =============================================================================
 * pic.c — 8259 PIC remap 與 EOI（Step 7）
 * =============================================================================
 *
 * 【硬體長相】兩顆 8259 串成主從（cascade）：
 *      主 PIC（port 0x20/0x21）：IRQ 0~7 （IRQ0=PIT 計時器、IRQ1=鍵盤…）
 *      從 PIC（port 0xA0/0xA1）：IRQ 8~15（接在主 PIC 的 IRQ2 線上）
 *  每顆兩個 port：command（0x20/0xA0）與 data（0x21/0xA1）。
 *
 * 【為什麼一定要 remap？】
 *  IBM PC 時代把 IRQ 0~7 設在向量 8~15——當年 Intel 說 0~31 保留給例外，
 *  IBM 沒理。到了 protected mode 這變成災難：IRQ0（計時器）的向量 8 正好是
 *  #DF double fault。不搬走的話，一開中斷（sti）計時器一跳，kernel 就把它
 *  當成 double fault 處理。解法：重新初始化兩顆 PIC，把 IRQ 0~15 搬到
 *  向量 32~47（0x20~0x2F）——緊接在 CPU 例外 0~31 之後。
 *
 * 【初始化序列 ICW1~ICW4】
 *  8259 沒有「只改向量」的指令，要改就得走完整份 4 步初始化，兩顆各一份：
 *      ICW1（command port）0x11：開始初始化 + 「後面還有 ICW4」
 *      ICW2（data port）   向量基底：主=32(0x20)、從=40(0x28)
 *      ICW3（data port）   主從怎麼接：主=0x04（IRQ2 那條線接從機，bit2=1）
 *                                      從=0x02（「我接在主機的第 2 腳」，二進位編號）
 *      ICW4（data port）   0x01：8086 模式（不是預設的 8080 古董模式）
 *  ICW1 送出後，這顆 PIC 就處於「等 ICW2/3/4」狀態，後續寫 data port 會被
 *  依序解讀成 ICW2、ICW3、ICW4——所以順序一步都不能亂。
 * ========================================================================== */

#include "pic.h"
#include "io.h"

#define PIC1_CMD   0x20     /* 主 PIC：command port */
#define PIC1_DATA  0x21     /* 主 PIC：data port（初始化後 = 遮罩暫存器 IMR）*/
#define PIC2_CMD   0xA0     /* 從 PIC：command port */
#define PIC2_DATA  0xA1     /* 從 PIC：data port */

#define ICW1_INIT  0x11     /* 開始初始化 + 需要 ICW4 */
#define ICW4_8086  0x01     /* 8086/88 模式 */
#define PIC_EOI    0x20     /* OCW2：non-specific End Of Interrupt */
#define PIC_SEOI   0x60     /* OCW2：specific EOI，低 3 位寫要清哪一條線 */
#define OCW3_IRR   0x0A     /* OCW3：之後讀 command port 讀到 IRR（PIC 的預設）*/
#define OCW3_ISR   0x0B     /* OCW3：之後讀 command port 讀到 ISR */


/* io_wait：對「除錯用」的 port 0x80 寫一個 byte，什麼事都不會發生，
 * 但耗掉約 1µs 匯流排時間。古董 8259 消化 ICW 比 CPU 發指令慢，
 * 每步之間停一拍才保險（QEMU 不需要，真硬體需要——習慣養好）。 */
static inline void io_wait(void) {
    outb(0x80, 0);
}

void pic_remap(void) {
    outb(PIC1_CMD, ICW1_INIT);   io_wait();   /* ICW1：兩顆都進入初始化狀態 */
    outb(PIC2_CMD, ICW1_INIT);   io_wait();

    outb(PIC1_DATA, PIC_IRQ_BASE);     io_wait();   /* ICW2：主 → 向量 32~39 */
    outb(PIC2_DATA, PIC_IRQ_BASE + 8); io_wait();   /* ICW2：從 → 向量 40~47 */

    outb(PIC1_DATA, 1 << PIC_CASCADE_IRQ); io_wait();   /* ICW3 主：bit2=1，IRQ2 接從機 */
    outb(PIC2_DATA, PIC_CASCADE_IRQ);      io_wait();   /* ICW3 從：我在主機的第 2 腳 */

    outb(PIC1_DATA, ICW4_8086);  io_wait();   /* ICW4：8086 模式 */
    outb(PIC2_DATA, ICW4_8086);  io_wait();

    /* 初始化完，data port 變回遮罩暫存器（IMR）。先全部遮罩（bit=1 是關），
     * 之後誰註冊了 handler 再開誰（見 irq.c）——沒人接的中斷不要放進來。 */
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);
}

/* pic_send_eoi：告訴 PIC「處理完了」。不送的話，PIC 會認為這條 IRQ 還在
 * 處理中，同優先權以下的中斷從此全部卡死——「忘記 EOI」的症狀就是
 * 計時器只跳一下就再也不動。
 * 規則：IRQ 0~7 送主 PIC；IRQ 8~15 是從 PIC 轉送的，「從機、主機都要送」
 *（主機看到的是 IRQ2 在服務中，也得清掉）。 */
void pic_send_eoi(uint8_t irq) {
    if (irq >= 8) {
        outb(PIC2_CMD, PIC_EOI);
    }
    outb(PIC1_CMD, PIC_EOI);
}

/* pic_clear_mask：把某條 IRQ 的遮罩位清 0（= 打開這條線）。
 * 開從 PIC（IRQ 8~15）的線時，主 PIC 的 IRQ2（cascade 線）也得開，
 * 不然從機的訊號到不了 CPU。 */
/* pic_send_eoi_specific：只清主 PIC 上「第 irq 條線」的 in-service 位（OCW2 = 0x60 | irq）。
 *  non-specific EOI 清的是「ISR 裡優先權最高的那一位」，大多時候就是剛處理完的那條；
 *  處理假的 IRQ15 時要清的是 IRQ2，指名比較保險。只用在主 PIC 的線（0~7）。 */
void pic_send_eoi_specific(uint8_t irq) {
    outb(PIC1_CMD, (uint8_t)(PIC_SEOI | (irq & 7)));
}

void pic_clear_mask(uint8_t irq) {
    if (irq >= 8) {
        outb(PIC2_DATA, inb(PIC2_DATA) & ~(uint8_t)(1 << (irq - 8)));
        irq = PIC_CASCADE_IRQ;                    /* 接著把主機的 cascade 線也打開 */
    }
    outb(PIC1_DATA, inb(PIC1_DATA) & ~(uint8_t)(1 << irq));
}

void pic_set_mask(uint8_t irq) {
    if (irq >= 8) {
        outb(PIC2_DATA, inb(PIC2_DATA) | (uint8_t)(1 << (irq - 8)));
        return;
    }
    outb(PIC1_DATA, inb(PIC1_DATA) | (uint8_t)(1 << irq));
}

/* pic_read_isr：讀兩顆 PIC 的 ISR（In-Service Register）：哪幾條線「已經交給 CPU、還沒收到 EOI」。
 *  command port 平常讀到的是 IRR（在排隊的線）；先寫 OCW3 0x0B，下一次讀才是 ISR。
 *  讀完寫回 0x0A，讓 PIC 回到預設的「讀 IRR」狀態。回傳值：低 8 位 = 主、高 8 位 = 從。 */
uint16_t pic_read_isr(void) {
    outb(PIC1_CMD, OCW3_ISR);
    outb(PIC2_CMD, OCW3_ISR);
    uint16_t isr = (uint16_t)(inb(PIC1_CMD) | (inb(PIC2_CMD) << 8));
    outb(PIC1_CMD, OCW3_IRR);
    outb(PIC2_CMD, OCW3_IRR);
    return isr;
}
