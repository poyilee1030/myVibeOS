/* =============================================================================
 * print.h — 印數字的小工具（Step 9 從 kernel.c 搬出來）
 * =============================================================================
 *  freestanding 沒有 printf。Step 7、8 在 kernel.c 裡各寫了一個 print_dec / print_hex8；
 *  Step 9 的 PMM 也要印位址，所以搬成共用的模組。全部經 vga_putchar 輸出（也鏡像到 COM1）。
 * ========================================================================== */
#ifndef PRINT_H
#define PRINT_H

#include "types.h"

void print_dec(uint32_t v);      /* 十進位，例：32480 */
void print_hex8(uint8_t v);      /* 兩位十六進位，不加 0x，例：2a */
void print_hex32(uint32_t v);    /* 0x 加八位十六進位，例：0x00100000 */
void print_hex64(uint64_t v);    /* 0x 加十六位十六進位，例：0x000000fd00000000 */

#endif /* PRINT_H */
