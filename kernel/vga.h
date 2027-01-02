/* =============================================================================
 * vga.h — VGA 文字模式驅動的公開介面（Step 5）
 * =============================================================================
 *  讓 kernel 其他部分能「印字到螢幕」，而不必知道 0xB8000、屬性 byte、CRTC
 *  游標埠這些細節。
 * ========================================================================== */
#ifndef VGA_H
#define VGA_H

#include "types.h"

/* VGA 文字模式的 16 種顏色（屬性 byte 的前景/背景各佔 4 bits）*/
enum vga_color {
    VGA_BLACK = 0, VGA_BLUE,        VGA_GREEN,       VGA_CYAN,
    VGA_RED,       VGA_MAGENTA,     VGA_BROWN,       VGA_LIGHT_GREY,
    VGA_DARK_GREY, VGA_LIGHT_BLUE,  VGA_LIGHT_GREEN, VGA_LIGHT_CYAN,
    VGA_LIGHT_RED, VGA_LIGHT_MAGENTA, VGA_YELLOW,    VGA_WHITE,
};

void vga_init(void);                          /* 清螢幕、游標歸零、設預設顏色、開硬體游標 */
void vga_clear(void);                         /* 用目前顏色把整個畫面填成空白 */
void vga_set_color(enum vga_color fg, enum vga_color bg);  /* 設定之後印字要用的前景/背景色 */
void vga_putchar(char c);                     /* 印一個字元（處理 \n \r \b \t、捲動、游標）*/
void vga_write(const char *s);                /* 印一個 null 結尾字串 */
void vga_hide(int hide);                      /* 1 = 圖形模式，印的字先只記在 RAM；0 = 文字模式回來了，整個畫面再畫一次（Step 52）*/

#endif /* VGA_H */
