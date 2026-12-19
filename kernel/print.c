/* =============================================================================
 * print.c — 印數字的小工具（見 print.h）
 * ========================================================================== */
#include "print.h"
#include "vga.h"

static const char hexdigits[] = "0123456789abcdef";

void print_dec(uint32_t v) {
    char buf[10];                   /* 32-bit 最大 4294967295，十位數 */
    int  i = 0;
    do {
        buf[i++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (i--) {
        vga_putchar(buf[i]);        /* 算出來是倒著的（個位數先），倒著印回來 */
    }
}

void print_hex8(uint8_t v) {
    vga_putchar(hexdigits[v >> 4]);
    vga_putchar(hexdigits[v & 0xF]);
}

void print_hex32(uint32_t v) {
    vga_write("0x");
    for (int shift = 28; shift >= 0; shift -= 4) {   /* 從最高的 4 bits 印起，固定八位 */
        vga_putchar(hexdigits[(v >> shift) & 0xF]);
    }
}

void print_hex64(uint64_t v) {
    print_hex32((uint32_t)(v >> 32));   /* 高 32 bits（帶 0x）*/
    uint32_t lo = (uint32_t)v;
    for (int shift = 28; shift >= 0; shift -= 4) {
        vga_putchar(hexdigits[(lo >> shift) & 0xF]);   /* 低 32 bits 接在後面，不再加 0x */
    }
}
