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
 * 【哪些頁可以配：frame_allocatable() 一個函式說了算】
 *  初始化時先把 bitmap 全部填 1（預設不能用），再逐頁問 frame_allocatable()，是的才清成 0；
 *  還頁時也問同一個函式。一頁要同時滿足三條才能配：
 *  1. 不在第一個 1 MB：BIOS 資料、VGA 的 0xB8000、kernel 自己（0x7E00 起）、
 *     RAM disk（Step 16，0x60000 起）、堆疊（0x90000 往下長）、bitmap 本身全都在這裡面，E820 卻把 0–0x9FBFF 報成 usable
 *  2. 整頁落在某一筆 usable 裡（不滿一頁的頭尾不要；地圖上沒寫到的洞自然不算）
 *  3. 不碰到任何一筆不能用的：BIOS 有時會回彼此重疊的兩筆，重疊時保留的那一筆贏
 *  另外，bitmap 若放不下第一個 1 MB（見 pmm_init 的 ②），它在 1 MB 以上佔的那幾頁也不能配。
 * ========================================================================== */

#include "pmm.h"
#include "e820.h"
#include "io.h"
#include "lock.h"
#include "layout.h"
#include "print.h"
#include "vga.h"
#include "heap.h"
#include "swap.h"

#define LOW_RESERVED   0x100000u      /* 第一個 1 MB：整塊不給配置器 */
#ifndef PMM_LOW_LIMIT                 /* 測試時可以用 -D 往下拉（tests/pmm-high.expect）*/
#define PMM_LOW_LIMIT  LOWMEM_LIMIT  /* 放在 kernel 後面的 bitmap 不准超過這裡：之後是堆疊（Step 16–21 這裡是 RAM disk）*/
#endif
#define FOUR_GB        0x100000000ull /* 32-bit 位址只到 4 GB；以上的 RAM 這一步不管 */
#define USER_ZONE      0x400000u      /* Step 24：使用者的頁從這裡（4 MB）配起，以下留給 page table */
#define HIGH_LIMIT     0x400000u      /* 改放 1 MB 以上時，bitmap 要在這之前結束：Step 10 只一對一映射前 4 MB，
                                       * 開分頁之後 PMM 仍用實體位址當指標讀 bitmap */

extern char __kernel_end[];           /* stage2.ld 定義：kernel（含 .bss）結束的位址 */

static const struct e820_entry *e820;  /* 0x508 的地圖（pmm_init 設）*/
static uint32_t  e820_n;               /* 地圖有幾筆 */
static uint32_t *bitmap;              /* 放在 kernel 後面、對齊 4 KB（pmm_init 算）*/
static uint32_t  total_frames;        /* bitmap 管幾格（0 到最高的可用位址）*/
static uint8_t  *extra;               /* 每個頁框「多出來」的使用者數（Step 26）；0 = 還沒有這張表 */
static uint32_t  free_frames;         /* 現在有幾格是 0 */
static uint32_t  promised;            /* 答應了行程、還沒配的頁數；永遠不超過空的頁框加空的 swap 格（Step 34、36）*/
static uint32_t  next_word;           /* 下一次從 bitmap 的第幾個 word 開始找（找空格的起點）*/
static uint32_t  next_user;           /* 同上，pmm_alloc_user_frame 用的起點：不會小於 4 MB 那一個 word（Step 24）*/
static uint32_t  bm_first, bm_frames;  /* bitmap 放在 1 MB 以上時，它佔的頁框 [bm_first, bm_first + bm_frames)；放在低處時 0 */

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

/* frame_allocatable：第 f 頁能不能交給配置器（檔頭的三條規則）。初始化與還頁都用它，
 * 兩邊的規則才不會不一致。64-bit 只做加法、比較、位移（見 pmm_init 的 ①）。 */
static int frame_allocatable(uint32_t f) {
    uint64_t lo = (uint64_t)f << 12;               /* 這一頁是 [lo, hi) */
    uint64_t hi = lo + PAGE_SIZE;
    if (lo < LOW_RESERVED) {
        return 0;                                  /* 規則 1 */
    }
    if (f - bm_first < bm_frames) {
        return 0;                                  /* bitmap 自己佔的頁（只有放在 1 MB 以上時才有）*/
    }
    int inside_usable = 0;
    for (uint32_t i = 0; i < e820_n; i++) {
        const struct e820_entry *e = &e820[i];
        if (!(e->acpi & 1) || e->length == 0) {
            continue;                              /* ACPI 說忽略的、長度 0 的：當作沒有這一筆 */
        }
        uint64_t b = e->base, end = e->base + e->length;
        if (e->type == E820_USABLE) {
            if (b <= lo && hi <= end) inside_usable = 1;   /* 規則 2：整頁都在裡面 */
        } else if (b < hi && lo < end) {
            return 0;                              /* 規則 3：和不能用的一筆有交集 */
        }
    }
    return inside_usable;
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
        } else if (!(map[i].acpi & 1)) {
            vga_write(" (ACPI: ignore)");      /* BIOS 清掉了「有效」位元：這一筆不算 */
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
    e820   = map;
    e820_n = n;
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

    /* ② bitmap 先放在 kernel 後面的第一個 4 KB 邊界。它在第一個 1 MB 裡，規則 1 會一起保留。
     *    放不下（kernel 長大、或 RAM 多到 bitmap 要上百 KB，會蓋到堆疊）就改放 1 MB 以上：
     *    找第一段「連續 n 頁都能配」的頁框，而且整段在一對一映射的 4 MB 以內。 */
    uint32_t words = (total_frames + 31) / 32;
    uint32_t bytes = words * 4;
    uint32_t start = ((uint32_t)__kernel_end + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    if (start + bytes > PMM_LOW_LIMIT) {
        uint32_t n = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
        uint32_t run = 0;
        start = 0;
        for (uint32_t f = LOW_RESERVED / PAGE_SIZE; f < HIGH_LIMIT / PAGE_SIZE && f < total_frames; f++) {
            run = frame_allocatable(f) ? run + 1 : 0;
            if (run == n) {
                bm_first  = f + 1 - n;
                bm_frames = n;               /* 從這裡起，frame_allocatable 把這幾頁當成不能配 */
                start     = bm_first * PAGE_SIZE;
                break;
            }
        }
        if (start == 0) {
            vga_write("pmm: PANIC: no room for the bitmap below the stack or in 1-4 MB\n");
            for (;;) __asm__ volatile ("cli; hlt");
        }
    }
    bitmap = (uint32_t *)start;

    /* ③ 先全部當成用掉：地圖上沒寫到的洞、保留區都不會被誤配 */
    for (uint32_t i = 0; i < words; i++) {
        bitmap[i] = 0xFFFFFFFFu;
    }
    free_frames = 0;

    /* ④ 逐頁問 frame_allocatable：可以配的才清成 0 */
    for (uint32_t f = 0; f < total_frames; f++) {
        if (frame_allocatable(f)) {
            frame_clear(f);
            free_frames++;
        }
    }
    next_word = 0;
    next_user = USER_ZONE / PAGE_SIZE / 32;

    vga_write("pmm: bitmap ");
    print_dec(bytes);
    vga_write(" bytes at ");
    print_hex32(start);
    if (bm_frames) {
        vga_write(" (above 1 MB, ");
        print_dec(bm_frames);
        vga_write(bm_frames == 1 ? " frame reserved)\n" : " frames reserved)\n");
    } else {
        vga_write("; first 1 MB reserved\n");
    }
    vga_write("pmm: ");
    print_dec(free_frames);
    vga_write(" free frames (");
    print_dec(free_frames / 256);                             /* 256 格 = 1 MB */
    vga_write(" MB) of ");
    print_dec(total_frames);
    vga_putchar('\n');
}

/* 從 bitmap 的第 *next 個 word 往後找第一個空格；找到就把 *next 移到那裡 */
static uint32_t alloc_from(uint32_t *next) {
    uint32_t words = (total_frames + 31) / 32;
    for (uint32_t w = *next; w < words; w++) {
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
                *next = w;                /* 下次從這個 word 接著找：前面的都滿了 */
                return f * PAGE_SIZE;
            }
        }
    }
    *next = words;                        /* 到底都滿了：還頁時起點才會往回移 */
    return 0;                             /* 0 不會是合法的答案：第 0 格在保留的 1 MB 裡 */
}

/* Step 43：這個檔案自己的一把鎖，保護 bitmap、free_frames、promised、extra 與兩個起點。
 *  每個函式自己拿、自己放，呼叫的人不用管，所以沒有拿大鎖的 #PF 也可以來要頁框。它排在順序的最後：拿著它的時候不會再去拿別的 */
static struct spinlock lock = { .rank = RANK_PMM };

static uint32_t take(void) {
    uint32_t flags = irq_save();
    spin_lock(&lock);
    return flags;
}

static void give(uint32_t flags) {
    spin_unlock(&lock);
    irq_restore(flags);
}

/* Step 25：「看到空格」與「標成用掉」之間不能被換走，不然另一個 task 會拿到同一頁；bitmap、計數、起點是一起改的。
 * system call 裡中斷本來就關著，但 pid 0 是開著中斷跑 process_spawn 的（Step 21 起重啟 shell）。 */
static uint32_t alloc_frame(void) {
    uint32_t flags = take();
    /* 答應過的不能拿。Step 36 起答應的可以靠 swap 還，但是搬頁也要有頁框可以輪流用：至少留 PMM_FLOOR 個。
     * 在硬碟上的頁也算：它們不在 promised 裡，可是一樣要有頁框才回得來 */
    uint32_t owed = promised + swap_total() - swap_free_slots();
    uint32_t floor = owed < PMM_FLOOR ? owed : PMM_FLOOR;
    uint32_t frame = free_frames + swap_free_slots() > promised && free_frames > floor ? alloc_from(&next_word) : 0;
    give(flags);
    return frame;
}

/* steady（Step 43）：「不夠」不一定是真的。別顆可能正在搬一頁：頁框先拿走，讀完硬碟才空出 swap 的那一格，中間少算一個。
 *  搬的人拿著大鎖，所以拿到大鎖再問一次，看到的就是搬完的樣子。1 = 剛剛才拿到，值得再問 */
static int steady(void) {
    uint32_t flags = irq_save();
    int again = !klock_mine();
    klock_need();
    irq_restore(flags);
    return again;
}

uint32_t pmm_alloc_frame(void) {
    uint32_t frame = alloc_frame();
    return frame || !steady() ? frame : alloc_frame();
}

/* Step 24：page directory 與 page table 一定要在一對一映射的 4 MB 裡（kernel 用實體位址改它們），
 * 而第一個 1 MB 不配出去，所以能放它們的只有 768 格。使用者的頁不挑位置（kernel 都經過虛擬位址寫），
 * 若也從最低的配起，一個程式 sbrk 3 MB 就把那 768 格用光，之後誰都不能 spawn。
 * 所以使用者的頁先從 4 MB 以上配；上面沒有了（或機器只有 4 MB）才往下拿。 */
static uint32_t alloc_user(void) {
    uint32_t frame = alloc_from(&next_user);
    return frame ? frame : alloc_from(&next_word);
}

/* 而且最後留 PMM_LOW_KEEP 個（高處先用完，所以留下來的在低處）：記憶體少的機器上，
 * 失敗的該是要不到記憶體的那個程式，不是之後的每一次 spawn。 */
uint32_t pmm_alloc_user_frame(void) {
    uint32_t flags = take();
    uint32_t frame = free_frames > promised + PMM_LOW_KEEP ? alloc_user() : 0;
    give(flags);
    return frame;
}

static int promise(uint32_t n) {
    uint32_t flags = take();
    uint32_t have = free_frames + swap_free_slots();   /* Step 36：放不下的可以搬到硬碟 */
    int ok = n == 0 ||                    /* sbrk(0)、break 還在同一頁裡：什麼都沒多要 */
             (n <= have && have - n >= promised + PMM_LOW_KEEP);
    if (ok) {
        promised += n;
    }
    give(flags);
    return ok;
}

int pmm_promise(uint32_t n) {
    return promise(n) || (steady() && promise(n)) ? 0 : -1;
}

void pmm_unpromise(uint32_t n) {
    uint32_t flags = take();
    promised -= n;
    give(flags);
}

/* Step 36：給使用者的頁一個頁框。先搬到空的比 PMM_LOW_KEEP 多為止，不是只搬一頁：
 * kernel 自己也會拿（fork 一次要好幾個），它拿掉的也在這裡補回來。真的沒有可以搬的，才動留著的那幾個 */
int pmm_low(void) {
    return free_frames <= PMM_LOW_KEEP && swap_total();
}

void pmm_make_room(void) {
    uint32_t flags = irq_save();
    klock_need();                         /* 騰位子要動別的行程的頁、用硬碟：這些還是大鎖保護的 */
    while (pmm_low() && swap_make_room() == 0) { }
    irq_restore(flags);
}

static uint32_t take_user(int from_promised) {
    if (pmm_low()) {
        pmm_make_room();                  /* 在拿自己的鎖之前：大鎖排在前面 */
    }
    uint32_t flags = take(), frame = 0;
    if (!from_promised || promised) {
        frame = alloc_user();
    }
    if (frame && from_promised) {
        promised--;
    }
    give(flags);
    return frame;
}

uint32_t pmm_take_user_frame(void) {
    return take_user(0);
}

uint32_t pmm_alloc_promised(void) {
    return take_user(1);
}

uint32_t pmm_alloc_promised_now(void) {
    uint32_t flags = take(), frame = promised ? alloc_user() : 0;
    promised -= frame != 0;
    give(flags);
    return frame;
}

static int free_frame(uint32_t addr) {
    if (addr & (PAGE_SIZE - 1)) {
        return -1;                        /* 沒有對齊 4 KB：不是 alloc 給出去的位址 */
    }
    uint32_t f = addr / PAGE_SIZE;
    if (f >= total_frames || !frame_allocatable(f) || !frame_used(f)) {
        return -1;                        /* 超出範圍、本來就不能配（保留區、洞）、或本來就空著（重複釋放）*/
    }
    if (extra && extra[f]) {
        extra[f]--;                       /* Step 26：還有別人在用，只是少一個人 */
        return 0;
    }
    frame_clear(f);
    free_frames++;
    if (f / 32 < next_word) {
        next_word = f / 32;               /* 還回來的格子在起點前面：起點往回移，才找得到它 */
    }
    if (f >= USER_ZONE / PAGE_SIZE && f / 32 < next_user) {
        next_user = f / 32;
    }
    return 0;
}

int pmm_free_frame(uint32_t addr) {
    uint32_t flags = take();
    int r = free_frame(addr);
    give(flags);
    return r;
}

void pmm_put_back(uint32_t frame) {
    uint32_t flags = take();
    free_frame(frame);
    promised++;
    give(flags);
}

void pmm_share_init(void) {
    uint8_t *t = kmalloc(total_frames);
    for (uint32_t f = 0; t && f < total_frames; f++) {
        t[f] = 0;
    }
    extra = t;                            /* 配不到就是 0：pmm_share_frame 失敗，fork 回 -ENOMEM，其他照常 */
}

int pmm_share_frame(uint32_t addr) {
    uint32_t f = addr / PAGE_SIZE, flags = take();
    int ok = extra && f < total_frames && extra[f] != 0xFF;
    if (ok) {
        extra[f]++;
    }
    give(flags);
    return ok ? 0 : -1;
}

int pmm_frame_shared(uint32_t addr) {
    uint32_t f = addr / PAGE_SIZE;
    return extra && f < total_frames && extra[f] != 0;
}

uint32_t pmm_free_count(void)   { return free_frames; }
uint32_t pmm_total_frames(void) { return total_frames; }
uint32_t pmm_promised(void)     { return promised; }
