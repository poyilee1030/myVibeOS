/* =============================================================================
 * vga.c — VGA 文字模式驅動（Step 5）
 * =============================================================================
 *
 * 【VGA 文字模式長怎樣？】
 *  開機後顯示卡預設是 80×25 的文字模式，畫面對應到記憶體位址 0xB8000。
 *  每一格(cell) 佔 2 bytes：
 *      低 byte = 字元的 ASCII 碼
 *      高 byte = 屬性(attribute)：低 4 bits 前景色、高 4 bits 背景色
 *  所以整個畫面是一個 80*25 = 2000 格、共 4000 bytes 的陣列。
 *
 * 【座標 → 記憶體位置】
 *  第 y 列、第 x 行那一格，在陣列中的索引是  y*80 + x （單位是「格」，不是 byte）。
 *  用 uint16_t* 來指 0xB8000，一次剛好讀寫一格(2 bytes)，索引就是格號，最直覺。
 *
 * 【這個驅動提供什麼】
 *  - vga_putchar：印一個字元，會處理換行/歸位/退格/Tab、自動換行、滿了就捲動。
 *  - 硬體游標：透過 CRTC I/O 埠 0x3D4/0x3D5 告訴顯示卡「閃爍游標要畫在第幾格」。
 * ========================================================================== */

#include "ansi.h"
#include "vga.h"
#include "io.h"
#include "serial.h"

#define VGA_MEM   ((volatile uint16_t *)0xB8000)  /* 文字緩衝區起點 */
#define VGA_COLS  80
#define VGA_ROWS  25

/* CRTC（CRT Controller）的兩個埠：先把「暫存器編號」寫到 0x3D4，
 * 再從 0x3D5 讀/寫那個暫存器的值。*/
#define CRTC_INDEX 0x3D4
#define CRTC_DATA  0x3D5

/* CRTC 內部暫存器編號。注意 14/15 在這裡是「暫存器編號」，
 * 跟下面游標形狀用的「掃描線 14/15」是兩回事，所以都取個名字以免混淆。*/
#define CRTC_CURSOR_START 0x0A      /* 游標起始掃描線（bit5=1 代表關閉游標）*/
#define CRTC_CURSOR_END   0x0B      /* 游標結束掃描線 */
#define CRTC_CURSOR_HIGH  14        /* 游標位置：高 byte */
#define CRTC_CURSOR_LOW   15        /* 游標位置：低 byte */

/* 硬體游標的形狀：掃描線 14~15＝底部一條橫線 */
#define CURSOR_SCANLINE_START 14
#define CURSOR_SCANLINE_END   15

/* 驅動的內部狀態：游標目前在哪一格，以及現在用什麼顏色印字 */
static size_t  cursor_row = 0;
static size_t  cursor_col = 0;
static uint8_t cur_color  = 0;
static struct ansi ansi;                          /* 收到一半的控制碼，與現在是不是反白（Step 57）*/

/* Step 52：畫面的內容在 RAM 裡也有一份。圖形模式時寫 0xB8000 沒有用，字先記在這裡，換回來再整份畫上去。
 *  捲動也從這一份讀：讀顯示記憶體比讀 RAM 慢得多 */
static uint16_t cells[VGA_COLS * VGA_ROWS];
static int hidden;                                /* 1 = 現在是圖形模式 */

static void put_cell(size_t i, uint16_t v) {
    cells[i] = v;
    if (!hidden) VGA_MEM[i] = v;
}

/* 把「前景/背景色」組成屬性 byte（高 4 bits 背景、低 4 bits 前景）*/
static uint8_t make_color(uint8_t fg, uint8_t bg) {
    return (uint8_t)(fg | (bg << 4));
}

/* 把「字元 + 屬性」組成一格 16-bit 的內容（高 byte 屬性、低 byte 字元）*/
static uint16_t make_entry(char c, uint8_t color) {
    return (uint16_t)((uint8_t)c) | ((uint16_t)color << 8);
}

/* 現在印字用的顏色：反白就是前景與背景對調 */
static uint8_t ink(void) {
    return ansi.reverse ? (uint8_t)(cur_color << 4 | cur_color >> 4) : cur_color;
}

/* -----------------------------------------------------------------------------
 * update_hw_cursor：把硬體閃爍游標移到目前的 (row, col)
 *   位置用「格號」表示：pos = row*80 + col，拆成高/低 byte 寫進 CRTC。
 * --------------------------------------------------------------------------- */
static void update_hw_cursor(void) {
    if (hidden) return;
    uint16_t pos = (uint16_t)(cursor_row * VGA_COLS + cursor_col);
    outb(CRTC_INDEX, CRTC_CURSOR_HIGH);         /* 選游標位置高 byte 暫存器 */
    outb(CRTC_DATA,  (uint8_t)(pos >> 8));
    outb(CRTC_INDEX, CRTC_CURSOR_LOW);          /* 選游標位置低 byte 暫存器 */
    outb(CRTC_DATA,  (uint8_t)(pos & 0xFF));
}

/* -----------------------------------------------------------------------------
 * enable_hw_cursor：開啟硬體游標，並設定它的形狀（掃描線 14~15＝底部一條橫線）
 *   CRTC 暫存器 0x0A 的 bit5=1 代表「關閉游標」，所以要把它清掉。
 * --------------------------------------------------------------------------- */
static void enable_hw_cursor(void) {
    outb(CRTC_INDEX, CRTC_CURSOR_START);
    outb(CRTC_DATA, (inb(CRTC_DATA) & 0xC0) | CURSOR_SCANLINE_START);  /* 設起始掃描線，且清掉「關閉」位元 */
    outb(CRTC_INDEX, CRTC_CURSOR_END);
    outb(CRTC_DATA, (inb(CRTC_DATA) & 0xE0) | CURSOR_SCANLINE_END);    /* 設結束掃描線 */
}

/* -----------------------------------------------------------------------------
 * scroll：整個畫面往上捲一列（最上面那列被擠掉），最後一列清空
 * --------------------------------------------------------------------------- */
static void scroll(void) {
    /* 把第 1~24 列各往上搬到第 0~23 列 */
    for (size_t y = 1; y < VGA_ROWS; y++) {
        for (size_t x = 0; x < VGA_COLS; x++) {
            put_cell((y - 1) * VGA_COLS + x, cells[y * VGA_COLS + x]);
        }
    }
    /* 把最後一列(第 24 列)填成空白 */
    for (size_t x = 0; x < VGA_COLS; x++) {
        put_cell((VGA_ROWS - 1) * VGA_COLS + x, make_entry(' ', ink()));
    }
    cursor_row = VGA_ROWS - 1;                  /* 游標停在最後一列 */
}

/* -----------------------------------------------------------------------------
 * 公開 API
 * --------------------------------------------------------------------------- */
void vga_set_color(enum vga_color fg, enum vga_color bg) {
    cur_color = make_color((uint8_t)fg, (uint8_t)bg);
}

/* 第 from 格到第 to 格之前，都變成空白 */
static void blank(size_t from, size_t to) {
    for (size_t i = from; i < to; i++) put_cell(i, make_entry(' ', ink()));
}

void vga_clear(void) {
    blank(0, VGA_COLS * VGA_ROWS);
    cursor_row = 0;
    cursor_col = 0;
    update_hw_cursor();
}

void vga_init(void) {
    serial_init();                                       /* 順手初始化序列埠，讓輸出能鏡像到 COM1 */
    cur_color = make_color(VGA_LIGHT_GREY, VGA_BLACK);   /* 預設：淺灰字、黑底 */
    enable_hw_cursor();
    vga_clear();
}

void vga_putchar(char c) {
    serial_putchar(c);                          /* 鏡像到序列埠，讓 -nographic/headless 也看得到 */

    switch (ansi_feed(&ansi, c)) {              /* Step 57：ESC 開頭的一串是命令，不是字 */
    case ANSI_PRINT:
        break;
    case ANSI_MOVE:
        cursor_row = (size_t)ansi.row;
        cursor_col = (size_t)ansi.col;
        update_hw_cursor();
        return;
    case ANSI_CLEAR_LINE:
        blank(cursor_row * VGA_COLS + cursor_col, (cursor_row + 1) * VGA_COLS);
        return;
    case ANSI_CLEAR_ALL:
        blank(0, VGA_COLS * VGA_ROWS);
        return;
    default:
        return;
    }
    switch (c) {
    case '\n':                                  /* 換行：到下一列開頭 */
        cursor_col = 0;
        cursor_row++;
        break;
    case '\r':                                  /* 歸位：回到本列開頭 */
        cursor_col = 0;
        break;
    case '\b':                                  /* 退格：游標左移一格（不抹除字元）*/
        if (cursor_col > 0) cursor_col--;
        break;
    case '\f':                                  /* Step 21：換頁 = 清畫面（ring 3 的 shell 的 clear 只能用 write）*/
        vga_clear();
        return;
    case '\t':                                  /* Tab：跳到下一個 8 的倍數欄位 */
        cursor_col = (cursor_col + 8) & ~((size_t)7);
        break;
    default:                                    /* 一般字元：寫進目前格子，游標右移 */
        put_cell(cursor_row * VGA_COLS + cursor_col, make_entry(c, ink()));
        cursor_col++;
        break;
    }

    if (cursor_col >= VGA_COLS) {               /* 超出右邊界 → 自動換行 */
        cursor_col = 0;
        cursor_row++;
    }
    if (cursor_row >= VGA_ROWS) {               /* 超出最後一列 → 捲動 */
        scroll();
    }
    update_hw_cursor();                         /* 每次都把硬體游標同步到新位置 */
}

void vga_write(const char *s) {
    for (size_t i = 0; s[i] != '\0'; i++) {
        vga_putchar(s[i]);
    }
}

void vga_hide(int hide) {
    hidden = hide;
    if (!hide) {
        for (size_t i = 0; i < VGA_COLS * VGA_ROWS; i++) VGA_MEM[i] = cells[i];
        update_hw_cursor();
    }
}
