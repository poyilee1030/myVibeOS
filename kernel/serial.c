/* =============================================================================
 * serial.c — 序列埠 (COM1) 輸出
 * =============================================================================
 *  進 protected mode 後，VGA 寫的是記憶體 0xB8000，在 -nographic 下看不到。
 *  這個模組把 16550 UART (COM1) 初始化好，vga_putchar 印的每個字都會同步送
 *  一份到這裡，讓 headless / CI 環境也觀察得到 kernel 的輸出。
 * ========================================================================== */

#include "serial.h"
#include "io.h"

#define COM1 0x3F8          /* COM1 的基底 I/O 埠 */

/* 16550 UART 暫存器（相對基底埠的位移）：
 *   +0 資料 / 除數低 byte    +1 IER / 除數高 byte    +2 FIFO 控制
 *   +3 線路控制 (LCR，bit7=DLAB)   +4 數據機控制 (MCR)   +5 線路狀態 (LSR) */
void serial_init(void) {
    outb(COM1 + 1, 0x00);   /* 關掉中斷 */
    outb(COM1 + 3, 0x80);   /* 開 DLAB，準備設鮑率除數 */
    outb(COM1 + 0, 0x03);   /* 除數低 byte = 3 → 38400 bps */
    outb(COM1 + 1, 0x00);   /* 除數高 byte = 0 */
    outb(COM1 + 3, 0x03);   /* 8 bits、無同位、1 stop bit；同時關掉 DLAB */
    outb(COM1 + 2, 0xC7);   /* 開 FIFO、清空收發、觸發門檻 14 bytes */
    outb(COM1 + 4, 0x0B);   /* 拉起 RTS/DSR、開 OUT2 */
}

/* 等發送保持暫存器(THR)空了再寫，免得覆蓋掉還沒送出的 byte。
 *   LSR(COM1+5) 的 bit5 = 1 代表 THR 已空、可以再塞一個 byte。 */
static void serial_write_byte(uint8_t b) {
    while ((inb(COM1 + 5) & 0x20) == 0) { }
    outb(COM1, b);
}

/* 送一個字元：把 '\n' 補成 "\r\n"，終端機才會正確換行並回到行首。 */
void serial_putchar(char c) {
    if (c == '\n') {
        serial_write_byte('\r');
    }
    serial_write_byte((uint8_t)c);
}
