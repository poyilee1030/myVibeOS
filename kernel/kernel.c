/* =============================================================================
 * kernel.c — kernel 進入點（Step 7：PIC remap + PIT 計時器）
 * =============================================================================
 *  這一步 kernel 接上第一個「真正的硬體中斷」：
 *    idt_init() / isr_install()   Step 6 的例外框架（地基不變）
 *    irq_install()                remap PIC：IRQ 0~15 → 向量 32~47，填 IDT
 *    pit_init(100)                PIT 設 100 Hz、掛上 IRQ0
 *    sti                          打開中斷總開關——tick 開始跳
 *
 *  驗證方式：主迴圈盯著 tick 計數器，每滿 100 tick（= 1 秒）印一行。
 *  數字持續跳動 = PIC remap、IDT gate、stub、EOI、PIT 分頻整條鏈全通。
 * ========================================================================== */

#include "vga.h"
#include "idt.h"
#include "isr.h"
#include "irq.h"
#include "pit.h"

#define PIT_HZ        100   /* tick 頻率：100 Hz → 一個 tick = 10ms */
#define DEMO_SECONDS  5     /* 主迴圈示範跑幾秒 */

/* print_dec：印十進位正整數（freestanding 沒 printf，自己來）*/
static void print_dec(uint32_t v) {
    char buf[10];
    int  i = 0;
    do {
        buf[i++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (i--) {
        vga_putchar(buf[i]);
    }
}

void kernel_main(void) {
    vga_init();

    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    vga_write("vibeOS -- PIC remap + PIT timer (Step 7)\n");
    vga_set_color(VGA_DARK_GREY, VGA_BLACK);
    vga_write("=========================================\n");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);

    idt_init();
    isr_install();
    vga_write("idt: 256 gates ready, exceptions 0..31 installed.\n");

    irq_install();
    vga_write("pic: IRQ 0..15 remapped to vectors 32..47 (all masked).\n");

    pit_init(PIT_HZ);
    vga_write("pit: channel 0 at ");
    print_dec(PIT_HZ);
    vga_write(" Hz, IRQ0 handler hooked & unmasked.\n");

    /* 到這裡 IDT 有 gate、PIC 搬好家、PIT 在數數——才允許開中斷總開關。
     * （順序反了 = 第一個 tick 直接 triple fault，見 Step 6/7 的常見錯誤。）*/
    __asm__ volatile ("sti");
    vga_write("sti: interrupts enabled -- the timer is now live.\n\n");

    /* 測試說明的數字直接印常數，改 PIT_HZ / DEMO_SECONDS 訊息不會過期 */
    vga_write("[test] counting ticks for ");
    print_dec(DEMO_SECONDS);
    vga_write(" seconds (");
    print_dec(PIT_HZ);
    vga_write(" Hz => ");
    print_dec(PIT_HZ);
    vga_write(" ticks/s):\n");

    /* 主迴圈：hlt 睡到「有中斷」才醒，醒來看 tick 到整秒了沒。
     * pit_ticks() 讀的是 IRQ0 handler 在改的 volatile 計數器——
     * 「中斷收資料、主迴圈慢慢處理」正是 Step 12 shell 的事件模型雛形。 */
    uint32_t sec = 0;
    while (sec < DEMO_SECONDS) {
        __asm__ volatile ("hlt");           /* 省電：沒中斷就別空轉 */
        uint32_t t = pit_ticks();           /* 讀一次存下來：比較與列印
                                             * 用同一個值，中間不會被中斷改掉 */
        if (t >= (sec + 1) * PIT_HZ) {
            sec++;
            vga_write("  tick=");
            print_dec(t);
            vga_write("  uptime=");
            print_dec(sec);
            vga_write("s\n");
        }
    }

    vga_set_color(VGA_LIGHT_GREEN, VGA_BLACK);
    vga_write("\n[test] PASS: PIC remap + EOI + PIT verified");
    vga_write(" -- interrupt chain is alive!\n");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    vga_write("Idling (hlt loop, interrupts stay on). Step 8: keyboard on IRQ1.\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
