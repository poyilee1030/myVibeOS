/* =============================================================================
 * swap.c — 頁框不夠時，把一頁搬到硬碟上（Step 36）
 * =============================================================================
 *
 * 【挑誰】時鐘演算法。CPU 每次用到一頁，會把 PTE 的 A 位元設成 1。指針沿著每個行程的每一頁繞：
 *    A = 1  最近用過：清成 0，給它第二次機會，看下一頁
 *    A = 0  繞了一圈回來都沒有人用：就是它
 *
 * 【搬走的兩種方法】
 *    可寫的頁      寫到 swap 區的一格，PTE 改記那一格
 *    唯讀的 text   直接丟掉，PTE 變 0：內容在檔案裡，要用再讀（Step 35）
 *  和別人共用的（COW、MAP_SHARED）不搬：要改的 PTE 不只一個，而這裡只找得到一個。
 *
 * 【順序】先寫完硬碟、再改 PTE、最後才還頁框。寫失敗的話什麼都還沒改。
 *  全程關中斷，而且硬碟是輪詢的、不會睡：從挑到還，這一頁的主人不會跑到一半。
 *
 * 【經過窗口看頁框】要搬的頁是別人的，現在的 CR3 看不到它；頁框又可能在 4 MB 以上，不能拿實體位址當指標。
 *  所以 kernel 區留一頁虛擬位址，要看哪個頁框就映射到那裡。
 * ========================================================================== */

#include "swap.h"
#include "ata.h"
#include "io.h"
#include "layout.h"
#include "lock.h"
#include "paging.h"
#include "pmm.h"
#include "print.h"
#include "task.h"
#include "vga.h"
#include "vm.h"

#define SLOTS        (SWAP_SECTORS / SECTORS_PER_PAGE)
#define SECTORS_PER_PAGE  (PAGE_SIZE / 512)
#define WINDOW       0xF4000000u              /* 網卡的暫存器在 0xF0000000 起 128 KB（Step 30）*/

static uint8_t users[SLOTS];                  /* 每一格有幾個 PTE 指著；0 = 空的 */
static uint32_t total, unused;
struct swap_stats swap_stats;

static struct vm *all;                        /* 全部的位址空間 */
static struct { struct vm *vm; int area; uint32_t va; } hand;   /* 時鐘的指針：停在哪一頁 */

void swap_init(void) {
    if (ata_sectors() < SWAP_LBA + SWAP_SECTORS || map_page(WINDOW, 0, PG_WRITE) != 0) {
        vga_write("swap: off (the disk is too small)\n");
        return;
    }
    total = unused = SLOTS;                   /* 開機時裡面是什麼都不管：記得哪一格是誰的那些 PTE，關機就沒了 */
    vga_write("swap: ");
    print_dec(SLOTS);
    vga_write(" pages (");
    print_dec(SWAP_SECTORS / 2);
    vga_write(" KB) at LBA ");
    print_dec(SWAP_LBA);
    vga_putchar('\n');
}

uint32_t swap_total(void)      { return total; }
uint32_t swap_free_slots(void) { return unused; }

static uint32_t slot_of(uint32_t pte) { return pte >> 12; }

void swap_share(uint32_t pte) { users[slot_of(pte)]++; }
int  swap_shared(uint32_t pte) { return users[slot_of(pte)] > 1; }

void swap_drop(uint32_t pte) {
    if (--users[slot_of(pte)] == 0) {
        unused++;
    }
}

static void *look_at(uint32_t frame) {
    map_page(WINDOW, frame, PG_WRITE);        /* page table 在 swap_init 就配好了：不會失敗 */
    return (void *)WINDOW;
}

int swap_load(uint32_t pte, uint32_t frame) {
    if (ata_read(SWAP_LBA + slot_of(pte) * SECTORS_PER_PAGE, SECTORS_PER_PAGE, look_at(frame)) != 0) {
        return -1;
    }
    swap_stats.in++;
    return 0;
}

void swap_add(struct vm *vm) {
    uint32_t irq = irq_save();
    vm->next = all;
    all = vm;
    irq_restore(irq);
}

void swap_remove(struct vm *vm) {
    uint32_t irq = irq_save();
    struct vm **link = &all;
    while (*link != vm) {
        link = &(*link)->next;
    }
    *link = vm->next;
    if (hand.vm == vm) {
        hand.vm = 0;                          /* 下次從頭開始 */
    }
    irq_restore(irq);
}

/* 指針往前一頁。走過最後一個行程的最後一段就回到開頭，那時回 1 */
static int advance(void) {
    int wrapped = 0;
    if (!hand.vm) {
        hand.vm = all;
        hand.area = 0;
        hand.va = all->area[0].start;
    } else {
        hand.va += PAGE_SIZE;
    }
    while (!wrapped && hand.va >= hand.vm->area[hand.area].end) {   /* 這一段看完了，或是空的 */
        if (++hand.area == VM_AREAS) {
            hand.area = 0;
            hand.vm = hand.vm->next;
            if (!hand.vm) {
                hand.vm = all;
                wrapped = 1;
            }
        }
        hand.va = hand.vm->area[hand.area].start;
    }
    return wrapped;
}

/* 指針現在指的這一頁搬走。0；不能搬 -1 */
static int evict(const struct vm_area *a, uint32_t pte) {
    uint32_t frame = pte & ~(PAGE_SIZE - 1), slot = 0;
    if (!(a->flags & VM_WRITE)) {
        pd_set(hand.vm->pd, hand.va, 0);
        pmm_put_back(frame);                  /* 又變成「答應了、還沒配」（Step 34）*/
        swap_stats.dropped++;
        return 0;
    }
    while (slot < total && users[slot]) slot++;
    if (slot == total || ata_write_fast(SWAP_LBA + slot * SECTORS_PER_PAGE, SECTORS_PER_PAGE, look_at(frame)) != 0) {
        return -1;
    }
    users[slot] = 1;
    unused--;
    pd_set(hand.vm->pd, hand.va, slot << 12 | PG_SWAPPED);   /* 清掉 TLB 之後，才沒有人看得到那個頁框 */
    pmm_free_frame(frame);
    swap_stats.out++;
    return 0;
}

int swap_make_room(void) {
    klock_assert("swap");
    uint32_t irq = irq_save();
    int r = -1;
    for (int laps = 0; total && all && r != 0 && laps < 3; ) {   /* 剩下的這一圈、清 A 的一圈、一定找得到的一圈 */
        laps += advance();
        const struct vm_area *a = &hand.vm->area[hand.area];
        task_stop(hand.vm);                     /* Step 42：它可能正在別顆上跑：停住了才看，不然看完它又寫了 */
        uint32_t pte = hand.va >= a->start && hand.va < a->end ? pd_lookup(hand.vm->pd, hand.va) : 0;
        if (!(pte & PG_PRESENT) || (a->flags & VM_SHARED) || pmm_frame_shared(pte & ~(PAGE_SIZE - 1))) {
            continue;
        }
        if (pte & PG_ACCESSED) {
            pd_set(hand.vm->pd, hand.va, pte & ~PG_ACCESSED);
        } else {
            r = evict(a, pte);
        }
    }
    task_stop(0);
    irq_restore(irq);
    return r;
}
