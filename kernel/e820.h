/* =============================================================================
 * e820.h — BIOS 記憶體地圖（int 0x15, EAX=0xE820）的格式與存放位置（Step 9）
 * =============================================================================
 *  E820 是 BIOS 服務，只能在 real mode 呼叫。所以 boot/stage2.S 在切 protected mode
 *  「之前」把整張地圖抓下來，存到固定的實體位址；32-bit 的 kernel 再來這裡讀。
 *
 *  存放位置：0x500 起是 BIOS Data Area（0x400–0x4FF）之後第一塊沒人用的低記憶體。
 *      0x500  uint32_t   筆數
 *      0x508  e820_entry 第 0 筆、第 1 筆……（每筆 24 bytes，最多 E820_MAX 筆）
 *  ⚠ 這三個數字在 boot/stage2.S 也寫了一份（組譯器看不懂 C 標頭），兩邊必須一致。
 * ========================================================================== */
#ifndef E820_H
#define E820_H

#include "types.h"

#define E820_COUNT_ADDR  0x500
#define E820_MAP_ADDR    0x508
#define E820_MAX         32

/* 型別（type 欄位）：只有 1 可以拿來用 */
#define E820_USABLE      1    /* 可用的 RAM */
#define E820_RESERVED    2    /* 保留（BIOS、主機板、對應到裝置的位址）*/
#define E820_ACPI        3    /* ACPI 表，讀完之後可以回收 */
#define E820_NVS         4    /* ACPI NVS，睡眠時要保留 */
#define E820_BAD         5    /* 壞掉的記憶體 */

/* 一筆地圖：位址與長度都是 64-bit（32-bit 的 BIOS 也能描述 4 GB 以上的 RAM）。
 * packed：照 BIOS 寫進去的 byte 排列讀，不讓編譯器插填充（這裡剛好沒有填充，寫明意圖）。 */
struct e820_entry {
    uint64_t base;            /* 起始實體位址 */
    uint64_t length;          /* 長度（bytes）*/
    uint32_t type;            /* 上面的 E820_* */
    uint32_t acpi;            /* ACPI 3.0 擴充屬性：bit 0 = 0 表示「忽略這一筆」*/
} __attribute__((packed));

#endif /* E820_H */
