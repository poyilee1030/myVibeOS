/* vga_host.c — 在主機上跑 kernel/vga.c（Step 57）：標準輸入的每個 byte 給 vga_putchar，最後把畫面印出來。scripts/edit-test.py 用
 *  當作現在是圖形模式，所以它只寫自己在 RAM 裡的那一份，不碰 0xB8000 與 CRTC。 */
#include <stdio.h>
#define size_t kernel_size_t          /* kernel/types.h 自己也有一個，寬度和主機的不一樣 */
#include "../../kernel/vga.c"

void serial_init(void) { }
void serial_putchar(char c) { (void)c; }

int main(void) {
    int c;
    vga_hide(1);
    cur_color = make_color(VGA_LIGHT_GREY, VGA_BLACK);
    vga_clear();
    while ((c = getchar()) != EOF) {
        vga_putchar((char)c);
        if (cursor_row >= VGA_ROWS || cursor_col >= VGA_COLS) return 1;
    }
    for (int i = 0; i < VGA_COLS * VGA_ROWS; i++) printf("%04x ", cells[i]);
    printf("%d %d\n", (int)cursor_col, (int)cursor_row);
    return 0;
}
