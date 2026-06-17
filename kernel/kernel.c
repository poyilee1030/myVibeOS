/* =============================================================================
 * kernel.c — kernel 進入點（Step 5：改用 VGA 文字驅動印字）
 * =============================================================================
 *  Step 4 是「直接硬寫 0xB8000」；這一步改用 vga.c 提供的驅動，
 *  kernel 不必再管座標、屬性 byte、捲動、游標這些細節。
 *
 *  kernel_main 印出一個 banner，再印 40 行編號文字「撐爆」畫面，
 *  藉此實際操出「自動換行 + 捲動」，最後示範 Tab / 退格 / 換色。
 * ========================================================================== */

#include "vga.h"

/* print_dec：把一個無號整數以十進位印出（freestanding 沒有 printf，自己來）。
 *   先把每一位數從低到高存進 buf，再反過來印。 */
static void print_dec(uint32_t n) {
    char buf[10];           /* 32-bit 無號數最多 10 位（4294967295），剛好夠 */
    int i = 0;
    if (n == 0) {
        vga_putchar('0');
        return;
    }
    while (n > 0) {
        buf[i++] = (char)('0' + (n % 10));
        n /= 10;
    }
    while (i > 0) {
        vga_putchar(buf[--i]);
    }
}

void kernel_main(void) {
    vga_init();

    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    vga_write("vibeOS -- VGA text-mode driver (Step 5)\n");
    vga_set_color(VGA_DARK_GREY, VGA_BLACK);
    vga_write("=======================================\n");

    /* 印 40 行編號文字：畫面只有 25 列，所以一定會觸發自動換行與捲動。
     * 捲動之後，最前面的 banner 會被擠出畫面，上方留下的是較後面的行號。 */
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    for (uint32_t i = 1; i <= 40; i++) {
        vga_write("line ");
        print_dec(i);
        vga_write(": the quick brown fox jumps\n");
    }

    /* 示範自動換行：這一行邏輯文字刻意超過 80 欄，驅動會自動折到下一列 */
    vga_set_color(VGA_YELLOW, VGA_BLACK);
    vga_write("WRAP demo -> this single logical line is intentionally wider than eighty columns so the driver must wrap it. END\n");

    /* 示範 Tab（跳到下一個 8 的倍數欄）與退格（游標左移後覆寫）*/
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    vga_write("tab:\tafter-tab\n");
    vga_write("backspaceXX\b\b!!\n");      /* XX 被 \b\b 退回後用 !! 覆寫 → backspace!! */

    vga_set_color(VGA_LIGHT_GREEN, VGA_BLACK);
    vga_write("VGA driver OK: 80x25, wrap, scroll, hw-cursor.\n");

    /* 之後沒事做，回到 stage2.S 的 hlt 迴圈。 */
}
