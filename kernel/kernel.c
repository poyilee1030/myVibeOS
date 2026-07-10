/* =============================================================================
 * kernel.c — kernel 進入點（Step 6：IDT 與中斷處理框架）
 * =============================================================================
 *  這一步 kernel 學會「接住」CPU 例外：
 *    idt_init()     建好 256 格的 IDT、用 lidt 告訴 CPU 表在哪
 *    isr_install()  把 0~31 號例外的處理 stub 填進表裡
 *
 *  然後做兩個實驗，展示 trap 與 fault 的差別：
 *    [test 1] int $3 觸發 3 號中斷點（trap）→ 處理完返回，kernel 繼續跑
 *    [test 2] 除以零觸發 0 號例外（fault）→ 不能返回，處理器印出現場後停機
 * ========================================================================== */

#include "vga.h"
#include "idt.h"
#include "isr.h"

void kernel_main(void) {
    vga_init();

    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    vga_write("vibeOS -- IDT & ISR framework (Step 6)\n");
    vga_set_color(VGA_DARK_GREY, VGA_BLACK);
    vga_write("=======================================\n");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);

    idt_init();
    vga_write("idt: 256 gates cleared, lidt loaded.\n");
    isr_install();
    vga_write("isr: exception handlers 0..31 installed.\n\n");

    /* [test 1] 中斷點是 trap：eip 指向下一條指令，ISR 返回後從這裡繼續。 */
    vga_write("[test 1] trigger breakpoint: int $3 (a trap; expect to come back)\n");
    __asm__ volatile ("int $3");
    vga_set_color(VGA_LIGHT_GREEN, VGA_BLACK);
    vga_write("[test 1] back from ISR via iret -- kernel is still alive!\n\n");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);

    /* [test 2] 除以零是 fault：eip 指向 div 那條指令本身，返回只會再炸一次，
     * 所以 isr_handler 對 fault 的策略是印出現場、停機。下一行的
     * "NOT REACHED" 印不出來才是正確的。
     *   用 inline 組語做，避免寫 C 的 1/0 造成未定義行為被編譯器整段拿掉。 */
    vga_write("[test 2] trigger divide-by-zero (a fault; handler will halt)\n");
    __asm__ volatile (
        "movl $1, %%eax\n\t"
        "xorl %%edx, %%edx\n\t"
        "xorl %%ecx, %%ecx\n\t"
        "divl %%ecx"                /* edx:eax / ecx，除數為 0 → #DE */
        : : : "eax", "ecx", "edx");

    vga_write("NOT REACHED: if you can read this, #DE was not caught.\n");
}
