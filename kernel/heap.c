/* =============================================================================
 * heap.c — kernel heap：kmalloc / kfree（Step 11）
 * =============================================================================
 *
 * 【區塊】heap 是一串緊貼著的區塊，每塊 = 16 bytes 標頭 + 資料：
 *      struct block { magic, size, prev, requested }
 *        magic     HEAP_USED 或 HEAP_FREE：同時表示「這是標頭」與「空著沒」
 *        size      資料區的大小（16 的倍數，不含標頭）
 *        prev      位址上的前一塊（第一塊是 0）：合併時要往前找
 *        requested 呼叫者當初要了幾 bytes（只為了觀察內部碎片）
 *  下一塊不用存：就在「自己 + 16 + size」。最後一塊的下一塊就是 heap_end。
 *
 * 【對齊】HEAP_START 對齊 4 KB、標頭 16 bytes、size 都是 16 的倍數，
 *  所以每一塊的資料區都從 16 的倍數開始，kmalloc 回傳的指標一定對齊 16。
 *
 * 【配置】first-fit：從第一塊往後找第一個夠大的空塊；大太多就切開（split）。
 *  找不到就 grow：向 PMM 要頁、map_page 接在 heap 尾端，再找一次。
 *  heap 的頁只透過虛擬位址使用，所以頁框可以在 4 MB 以外（和 Step 10 的頁表不同）。
 *
 * 【釋放】標記成空，再和位址上相鄰的空塊合併（coalesce）：先後面、再前面。
 *  不合併的話，heap 會被切成很多小空塊，加起來夠大卻沒有一塊放得下（外部碎片）。
 * ========================================================================== */

#include "heap.h"
#include "lock.h"
#include "paging.h"
#include "pmm.h"
#include "print.h"
#include "vga.h"
#include "io.h"

#define HEAP_USED   0xA110CA7Eu   /* "allocate" */
#define HEAP_FREE   0xF2EEB10Cu   /* "free block" */
#define HDR         16u           /* sizeof(struct block) */

struct block {
    uint32_t magic;
    uint32_t size;
    struct block *prev;
    uint32_t requested;
};

static uint32_t heap_end = HEAP_START;   /* 已映射範圍的結尾（不含）；= HEAP_START 表示還沒有任何頁 */

static struct block *first_block(void) {
    return heap_end > HEAP_START ? (struct block *)HEAP_START : 0;
}

/* block_ok：這個標頭還可信嗎？size 是使用者寫得壞的欄位（越界寫入），跟著壞的 size 走，
 * 可能繞回自己（無限迴圈）或跳進沒映射的位址（#PF）。magic 不認得、size 不是 16 的倍數、
 * 或區塊會超出 heap，都當成壞了。 */
static int block_ok(struct block *b) {
    return (b->magic == HEAP_USED || b->magic == HEAP_FREE) && (b->size & (HEAP_ALIGN - 1)) == 0 &&
           b->size <= heap_end - (uint32_t)b - HDR;
}

/* next_block：下一塊在「自己 + 16 + size」；標頭壞了就當串列到此為止 */
static struct block *next_block(struct block *b) {
    if (!block_ok(b)) {
        return 0;
    }
    uint32_t n = (uint32_t)b + HDR + b->size;
    return n < heap_end ? (struct block *)n : 0;
}

static struct block *last_block(void) {
    struct block *b = first_block();
    while (b && next_block(b)) {
        b = next_block(b);
    }
    return b;
}

static uint32_t round_up(uint32_t n, uint32_t a) {
    return (n + a - 1) & ~(a - 1);
}

/* grow：再映射 pages 頁接在 heap 尾端，新空間併進最後一個空塊（或變成新的空塊）。
 * 回傳實際接上的頁數；PMM 沒頁或 page table 配不到就少接（可能是 0）。*/
static uint32_t grow(uint32_t pages) {
    if (pages > (HEAP_LIMIT - heap_end) / PAGE_SIZE) {
        return 0;                                   /* 超過 heap 的上限 */
    }
    struct block *last = last_block();              /* 先記下來：heap_end 一動，「最後一塊」就變了 */
    uint32_t old_end = heap_end;
    uint32_t got = 0;
    for (; got < pages; got++) {
        uint32_t frame = pmm_alloc_frame();
        if (frame == 0) {
            break;
        }
        if (map_page(heap_end, frame, PG_WRITE) != 0) {
            pmm_free_frame(frame);
            break;
        }
        heap_end += PAGE_SIZE;
    }
    if (got == 0) {
        return 0;
    }
    uint32_t added = got * PAGE_SIZE;
    if (last && last->magic == HEAP_FREE) {
        last->size += added;                        /* 尾端本來就空著：直接變大 */
    } else {
        struct block *b = (struct block *)old_end;  /* 新的一塊：標頭放在新頁的開頭 */
        b->magic = HEAP_FREE;
        b->size = added - HDR;
        b->prev = last;
        b->requested = 0;
    }
    return got;
}

void heap_init(void) {
    grow(1);
    uint32_t blocks, free_blocks, free_bytes, pages;
    heap_walk(&blocks, &free_blocks, &free_bytes, &pages);
    vga_write("heap: ");
    print_hex32(HEAP_START);
    vga_write(" - ");
    print_hex32(heap_end - 1);
    vga_write(" (");
    print_dec(pages);
    vga_write(pages == 1 ? " page), " : " pages), ");
    print_dec(free_blocks);
    vga_write(free_blocks == 1 ? " free block of " : " free blocks of ");
    print_dec(free_bytes);
    vga_write(" bytes\n");
}

/* split：b 夠大時切成「剛好 need」與「剩下的空塊」。剩下的連一個最小區塊都放不下就不切 */
static void split(struct block *b, uint32_t need) {
    if (b->size < need + HDR + HEAP_ALIGN) {
        return;
    }
    struct block *rest = (struct block *)((uint32_t)b + HDR + need);
    rest->magic = HEAP_FREE;
    rest->size = b->size - need - HDR;
    rest->prev = b;
    rest->requested = 0;
    b->size = need;
    struct block *after = next_block(rest);
    if (after) {
        after->prev = rest;                         /* 後面那塊的「前一塊」換人了 */
    }
}

static void *heap_alloc(uint32_t size) {
    if (size == 0 || size > HEAP_LIMIT - HEAP_START) {
        return 0;
    }
    uint32_t need = round_up(size, HEAP_ALIGN);
    for (;;) {
        struct block *last = 0;
        for (struct block *b = first_block(); b && block_ok(b); b = next_block(b)) {
            if (b->magic == HEAP_FREE && b->size >= need) {     /* first-fit */
                split(b, need);
                b->magic = HEAP_USED;
                b->requested = size;
                return (void *)((uint32_t)b + HDR);
            }
            last = b;
        }
        /* 走到一半就斷了（標頭壞了）：長大也走不到新的空間，不要把 heap 撐到上限 */
        if (heap_end != HEAP_START && (!last || (uint32_t)last + HDR + last->size != heap_end)) {
            vga_write("kmalloc: heap is corrupted, giving up\n");
            return 0;
        }
        /* 沒有夠大的空塊：算還差多少，向 PMM 要頁 */
        uint32_t have = (last && last->magic == HEAP_FREE) ? last->size : 0;
        uint32_t deficit = (last && last->magic == HEAP_FREE) ? need - have : need + HDR;
        if (grow(round_up(deficit, PAGE_SIZE) / PAGE_SIZE) == 0) {
            return 0;
        }
    }
}

/* merge：b 和它後面那塊（必須是空的）併成一塊 */
static void merge_with_next(struct block *b) {
    struct block *n = next_block(b);
    b->size += HDR + n->size;
    n->magic = 0;                                   /* 舊標頭作廢：免得之後被誤認成一塊 */
    struct block *after = next_block(b);
    if (after) {
        after->prev = b;
    }
}

uint32_t kfree_refused;

static void heap_free(void *p) {
    if (!p) {
        return;
    }
    struct block *b = (struct block *)((uint32_t)p - HDR);
    /* 走一遍確認 p 真的是某一塊的資料區開頭：magic 可能剛好被使用者的資料寫出來，不能只看它 */
    struct block *x = first_block();
    while (x && x != b) {
        x = next_block(x);
    }
    if (!x) {
        vga_write("kfree: ");
        print_hex32((uint32_t)p);
        vga_write(" is not a heap block, ignored\n");
        kfree_refused++;
        return;
    }
    if (!block_ok(b)) {
        vga_write("kfree: header of ");        /* 位置對，標頭卻被蓋掉了：多半是前一塊寫超過 */
        print_hex32((uint32_t)p);
        vga_write(" is corrupted, ignored\n");
        kfree_refused++;
        return;
    }
    if (b->magic == HEAP_FREE) {
        vga_write("kfree: double free of ");
        print_hex32((uint32_t)p);
        vga_write(", ignored\n");
        kfree_refused++;
        return;
    }
    b->magic = HEAP_FREE;
    b->requested = 0;
    struct block *n = next_block(b);
    if (n && n->magic == HEAP_FREE) {
        merge_with_next(b);
    }
    if (b->prev && b->prev->magic == HEAP_FREE) {
        merge_with_next(b->prev);
    }
}

/* -----------------------------------------------------------------------------
 * 對外的入口：關中斷再動 heap（Step 13）
 *  有了多工之後，task A 可能在 heap_alloc 改串列改到一半時被 IRQ0 換走，task B 接著也呼叫 kmalloc，
 *  兩邊看到的是一個切到一半的 heap。單一 CPU 上最簡單的鎖就是「改的時候不准被中斷」：
 *  記下 IF、cli，做完照原樣還原（呼叫前本來就關著的，例如 schedule 裡的 reap，還原後仍然關著）。
 * --------------------------------------------------------------------------- */
void *kmalloc(uint32_t size) {
    klock_assert("kmalloc");
    uint32_t flags = irq_save();
    void *p = heap_alloc(size);
    irq_restore(flags);
    return p;
}

void kfree(void *p) {
    klock_assert("kfree");
    uint32_t flags = irq_save();
    heap_free(p);
    irq_restore(flags);
}

int heap_walk(uint32_t *blocks, uint32_t *free_blocks, uint32_t *free_bytes, uint32_t *pages) {
    uint32_t flags = irq_save();
    int ok = 0;
    uint32_t nb = 0, nf = 0, fb = 0;
    struct block *prev = 0;
    uint32_t addr = HEAP_START;
    while (addr < heap_end) {
        struct block *b = (struct block *)addr;
        if ((b->magic != HEAP_USED && b->magic != HEAP_FREE) || b->prev != prev ||
            b->size > heap_end - addr - HDR) {     /* 大小被改壞：會跳出 heap */
            ok = -1;                                /* 標頭壞了：後面的位置都不可信，停在這裡 */
            break;
        }
        if (b->magic == HEAP_FREE && prev && prev->magic == HEAP_FREE) {
            ok = -2;                                /* 兩個空塊相鄰：該合併的沒合併（結構沒壞，繼續數）*/
        }
        nb++;
        if (b->magic == HEAP_FREE) {
            nf++;
            fb += b->size;
        }
        prev = b;
        addr += HDR + b->size;
    }
    if (ok == 0 && addr != heap_end) {
        ok = -1;                                    /* 最後一塊沒有剛好結束在 heap_end */
    }
    *blocks = nb;
    *free_blocks = nf;
    *free_bytes = fb;
    *pages = (heap_end - HEAP_START) / PAGE_SIZE;
    irq_restore(flags);
    return ok;
}
