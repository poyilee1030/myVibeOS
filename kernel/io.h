/* =============================================================================
 * io.h — 存取 I/O 埠的基本工具（inb / outb）
 * =============================================================================
 *  x86 的周邊（VGA 游標、PIC、PIT、鍵盤…）很多是透過「I/O 埠」溝通，
 *  而 C 沒有 I/O 指令，必須用 inline 組語包成函式。整個 kernel 共用這一份。
 * ========================================================================== */
#ifndef IO_H
#define IO_H

#include "types.h"

/* outb：把一個 byte 寫到指定 I/O 埠。
 *   "a"(val)   → 放進 AL（out 規定來源是 AL）
 *   "Nd"(port) → 放進 DX，或當成 0~255 的立即數 */
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

/* inb：從指定 I/O 埠讀回一個 byte。
 *   "=a"(ret)  → 結果從 AL 取出
 *   "Nd"(port) → DX 或立即數 */
static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

#endif /* IO_H */
