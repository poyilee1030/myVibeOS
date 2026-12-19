/* =============================================================================
 * pmm.c — 實體記憶體管理：E820 地圖 → bitmap 配置器（Step 9）
 * =============================================================================
 *
 * 【要回答的問題】這台機器有多少 RAM？哪些位址可以放東西？
 *  CPU 自己不知道。BIOS 知道，但只在 real mode 回答（int 0x15, E820），
 *  所以 stage2.S 在切 protected mode 之前先問好、把答案放在 0x500（見 e820.h）。
 *
 * 【bitmap 的形狀】實體記憶體切成 4 KB 一格的頁框，第 f 格的位址 = f * 4096。
 *  bitmap 的第 f 個 bit 記錄第 f 格：1 = 用掉或不能用、0 = 空著。
 *      bitmap[f / 32] 的第 (f % 32) 個 bit（從最右邊、bit 0 數起）
 *  128 MiB 的機器有 32736 格，bitmap 只要 32736 / 8 ≈ 4 KB。
 *
 * 【初始化的順序：先全部當成用掉，再挖出可用的】
 *  1. bitmap 全部填 1（預設不能用：地圖上沒寫到的洞、保留區都不會被誤配）
 *  2. 照 E820 每一塊「usable」把裡面完整的頁框清成 0
 *  3. 第一個 1 MB 整塊再標回 1：BIOS 資料、VGA 的 0xB8000、kernel 自己（0x7E00 起）、
 *     堆疊（0x90000 往下長）、bitmap 本身全都在這裡面，E820 卻把 0–0x9FBFF 報成 usable
 * ========================================================================== */

#include "pmm.h"
#include "e820.h"
#include "print.h"
#include "vga.h"

#define LOW_RESERVED   0x100000u      /* 第一個 1 MB：整塊不給配置器 */
#define STACK_BOTTOM   0x80000u       /* 堆疊從 0x90000 往下長；bitmap 不准超過這裡（留 64 KB 給堆疊）*/
#define FOUR_GB        0x100000000ull /* 32-bit 位址只到 4 GB；以上的 RAM 這一步不管 */

extern char __kernel_end[];           /* stage2.ld 定義：kernel（含 .bss）結束的位址 */

static uint32_t *bitmap;              /* 放在 kernel 後面、對齊 4 KB（pmm_init 算）*/
static uint32_t  total_frames;        /* bitmap 管幾格（0 到最高的可用位址）*/
static uint32_t  free_frames;         /* 現在有幾格是 0 */
static uint32_t  next_word;           /* 下一次從 bitmap 的第幾個 word 開始找（找空格的起點）*/

/* 第 f 格：在哪個 word、哪個 bit */
static inline void frame_set(uint32_t f)   { bitmap[f / 32] |=  (1u << (f % 32)); }
static inline void frame_clear(uint32_t f) { bitmap[f / 32] &= ~(1u << (f % 32)); }
static inline int  frame_used(uint32_t f)  { return (bitmap[f / 32] >> (f % 32)) & 1; }

static const char *type_name(uint32_t type) {
    switch (type) {
    case E820_USABLE:   return "usable";
    case E820_RESERVED: return "reserved";
    case E820_ACPI:     return "ACPI reclaimable";
    case E820_NVS:      return "ACPI NVS";
    case E820_BAD:      return "bad";
    default:            return "unknown";
    }
}

/* 這一筆能不能用：型別是 usable，而且 ACPI 3.0 的「有效」位元沒有被 BIOS 清掉
 *（stage2 在每次呼叫前先填 1，只回 20 bytes 的舊 BIOS 也算有效）*/
static int entry_usable(const struct e820_entry *e) {
    return e->type == E820_USABLE && (e->acpi & 1) && e->length != 0;
}

static void print_map(const struct e820_entry *map, uint32_t n) {
    vga_write("e820: ");
    print_dec(n);
    vga_write(" entries from BIOS (saved at 0x500 by stage2)\n");
    for (uint32_t i = 0; i < n; i++) {
        uint64_t end = map[i].base + map[i].length - 1;     /* 最後一個 byte 的位址（含）*/
        vga_write("  [");
        print_dec(i);
        vga_write("] ");
        if (end >= FOUR_GB) {
            print_hex64(map[i].base);       /* 4 GB 以上要 64-bit 才寫得下 */
            vga_write(" - ");
            print_hex64(end);
        } else {
            print_hex32((uint32_t)map[i].base);
            vga_write(" - ");
            print_hex32((uint32_t)end);
        }
        vga_write("  ");
        vga_write(type_name(map[i].type));
        if (map[i].base >= FOUR_GB) {
            vga_write(" (above 4 GB, ignored)");
        }
        vga_putchar('\n');
    }
}

void pmm_init(void) {
    uint32_t n = *(volatile uint32_t *)E820_COUNT_ADDR;
    const struct e820_entry *map = (const struct e820_entry *)E820_MAP_ADDR;
    if (n > E820_MAX) {
        n = E820_MAX;                  /* stage2 最多存 E820_MAX 筆；超過代表 0x500 被別人寫壞了 */
    }
    print_map(map, n);

    /* ① 最高的可用位址 → bitmap 要管幾格。64-bit 的值只做加法、比較、位移：
     *    64-bit 除法要呼叫 libgcc 的 __udivdi3，我們沒有連 libgcc（Step 0 的伏筆）。 */
    uint64_t top = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (!entry_usable(&map[i]) || map[i].base >= FOUR_GB) {
            continue;
        }
        uint64_t end = map[i].base + map[i].length;
        if (end > FOUR_GB) end = FOUR_GB;
        if (end > top) top = end;
    }
    total_frames = (uint32_t)(top >> 12);                    /* ÷ 4096，無條件捨去 */

    /* ② bitmap 放在 kernel 後面的第一個 4 KB 邊界。它在第一個 1 MB 裡，③ 會一起保留。 */
    uint32_t words = (total_frames + 31) / 32;
    uint32_t start = ((uint32_t)__kernel_end + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    bitmap = (uint32_t *)start;
    if (start + words * 4 > STACK_BOTTOM) {
        vga_write("pmm: PANIC: bitmap would overlap the stack\n");
        for (;;) __asm__ volatile ("cli; hlt");
    }

    /* ③ 先全部當成用掉 */
    for (uint32_t i = 0; i < words; i++) {
        bitmap[i] = 0xFFFFFFFFu;
    }
    free_frames = 0;

    /* ④ 每一塊 usable 裡「完整」的頁框清成 0：起點往上對齊、終點往下對齊，
     *    不滿 4 KB 的頭尾不要（半格可能和保留區共用一頁）。 */
    for (uint32_t i = 0; i < n; i++) {
        if (!entry_usable(&map[i]) || map[i].base >= FOUR_GB) {
            continue;
        }
        uint64_t end   = map[i].base + map[i].length;
        if (end > FOUR_GB) end = FOUR_GB;
        uint32_t first = (uint32_t)((map[i].base + PAGE_SIZE - 1) >> 12);
        uint32_t last  = (uint32_t)(end >> 12);               /* 不含 */
        for (uint32_t f = first; f < last && f < total_frames; f++) {
            if (frame_used(f)) {          /* 兩筆 usable 重疊時不要重複計數 */
                frame_clear(f);
                free_frames++;
            }
        }
    }

    /* ⑤ 第一個 1 MB 標回用掉 */
    for (uint32_t f = 0; f < LOW_RESERVED / PAGE_SIZE && f < total_frames; f++) {
        if (!frame_used(f)) {
            frame_set(f);
            free_frames--;
        }
    }
    next_word = 0;

    vga_write("pmm: bitmap ");
    print_dec(words * 4);
    vga_write(" bytes at ");
    print_hex32(start);
    vga_write("; first 1 MB reserved\n");
    vga_write("pmm: ");
    print_dec(free_frames);
    vga_write(" free frames (");
    print_dec(free_frames / 256);                             /* 256 格 = 1 MB */
    vga_write(" MB) of ");
    print_dec(total_frames);
    vga_putchar('\n');
}

uint32_t pmm_alloc_frame(void) {
    uint32_t words = (total_frames + 31) / 32;
    for (uint32_t w = next_word; w < words; w++) {
        if (bitmap[w] == 0xFFFFFFFFu) {
            continue;                     /* 32 格全滿：一次跳過一整個 word */
        }
        for (uint32_t b = 0; b < 32; b++) {
            uint32_t f = w * 32 + b;
            if (f >= total_frames) {
                break;                    /* 最後一個 word 的尾巴超出管理範圍 */
            }
            if (!frame_used(f)) {
                frame_set(f);
                free_frames--;
                next_word = w;            /* 下次從這個 word 接著找：前面的都滿了 */
                return f * PAGE_SIZE;
            }
        }
    }
    return 0;                             /* 0 不會是合法的答案：第 0 格在保留的 1 MB 裡 */
}

int pmm_free_frame(uint32_t addr) {
    if (addr & (PAGE_SIZE - 1)) {
        return -1;                        /* 沒有對齊 4 KB：不是 alloc 給出去的位址 */
    }
    uint32_t f = addr / PAGE_SIZE;
    if (addr < LOW_RESERVED || f >= total_frames || !frame_used(f)) {
        return -1;                        /* 保留區、超出範圍、或本來就空著（重複釋放）*/
    }
    frame_clear(f);
    free_frames++;
    if (f / 32 < next_word) {
        next_word = f / 32;               /* 還回來的格子在起點前面：起點往回移，才找得到它 */
    }
    return 0;
}

uint32_t pmm_free_count(void)   { return free_frames; }
uint32_t pmm_total_frames(void) { return total_frames; }
