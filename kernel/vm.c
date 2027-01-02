/* =============================================================================
 * vm.c — VMA 與「用到才配頁」（Step 34）
 * =============================================================================
 *
 * 【#PF 時先問「是不是你的」，再配頁】順序反過來，任何野指標都會變成合法的記憶體。
 *
 * 【不多答應】kernel 記一個數字：答應了、還沒配的頁有幾頁（pmm.c 的 promised），它不能超過空的頁框
 *  （Step 36 起：加上空的 swap 格）。
 *  所以 sbrk 成功之後，寫的時候一定配得到；配不到的事在 sbrk、fork 的當下就用 -12 說清楚。
 *  帳是這樣走的（Step 35 起每一段都算，text 也是用到才讀進來）：
 *      vm_add、vm_sbrk        n 頁                              +n
 *      vm_fault、COW          兌現一頁（pmm_alloc_promised）    −1
 *      vm_fork                子行程以後可能還要配的            +copies
 *      vm_munmap、vm_destroy  還沒兌現的不要了                  −owed
 *  Step 36 起上限是「空的頁框＋空的 swap 格」。頁搬出去（頁框 +1、格子 −1）和讀回來（反過來）總和不變。
 *
 * 【頁的內容從哪裡來】（Step 35）一段 VMA 可以對到檔案的一段。#PF 時在檔案範圍裡的 bytes 從硬碟讀，其他的是 0。
 *  載入程式也是這件事：elf_load 只登記，跑到哪一頁才讀哪一頁。
 * ========================================================================== */

#include "vm.h"
#include "elf.h"
#include "file.h"
#include "heap.h"
#include "io.h"
#include "lock.h"
#include "paging.h"
#include "pmm.h"
#include "swap.h"
#include "syscall_nr.h"
#include "task.h"

#define PAGE_DOWN(v)  ((v) & ~(PAGE_SIZE - 1))
#define PAGE_UP(v)    PAGE_DOWN((v) + PAGE_SIZE - 1)
#define LARGE_REGION  0x400000u                    /* 一張 page table 管 4 MB */

static uint32_t pages_of(const struct vm_area *a) {
    return (PAGE_UP(a->end) - a->start) / PAGE_SIZE;
}

/* 不在記憶體裡的這一頁，還欠一個頁框嗎。沒配過的都欠。
 * Step 36：搬到硬碟上的，佔著的是 swap 的一格，不欠；和別人指著同一格的欠：誰要用誰讀一份 */
static int page_owed(uint32_t pte) {
    return !(pte & PG_SWAPPED) || swap_shared(pte);
}

static uint32_t owed(const struct vm *vm, const struct vm_area *a) {
    uint32_t n = 0;
    for (uint32_t v = a->start; v < PAGE_UP(a->end); v += PAGE_SIZE) {
        uint32_t pte = pd_lookup(vm->pd, v);
        n += !(pte & PG_PRESENT) && page_owed(pte);
    }
    return n;
}

/* 一段的頁全部不要了：清 PTE、清 TLB、還頁框。回傳這一段還欠幾個：沒配過的，加上和別的行程共用的 COW 頁（誰寫就要多一份）。
 * 照 VMA 表數，不看 PTE 可不可寫：答應是一段一段答應的，還也要照同一張表。
 * Step 43：邊還邊數，不能先數完再還：共用的另一邊可能正在別顆上把那一頁分開，數的時候有兩個人、還的時候只剩一個 */
static uint32_t drop_pages(struct vm *vm, const struct vm_area *a) {
    uint32_t n = 0;
    for (uint32_t v = a->start; v < PAGE_UP(a->end); v += PAGE_SIZE) {
        uint32_t pte = pd_lookup(vm->pd, v);
        if (pte & PG_PRESENT) {
            n += pd_unmap(vm->pd, v) == 1 && a->flags == VM_WRITE;
        } else {
            n += (uint32_t)page_owed(pte);
            pd_unmap(vm->pd, v);                   /* 在硬碟上的：還那一格 */
        }
    }
    return n;
}

/* fork 要替子行程答應幾頁：各寫各的那些全部；text 與 MAP_SHARED 只有還沒配的（配好的以後永遠是同一份）*/
static uint32_t copies(const struct vm *vm) {
    uint32_t n = 0;
    for (int i = 0; i < VM_AREAS; i++) {
        n += vm->area[i].flags == VM_WRITE ? pages_of(&vm->area[i]) : owed(vm, &vm->area[i]);
    }
    return n;
}

struct vm *vm_create(void) {
    struct vm *vm = kmalloc(sizeof *vm);
    if (!vm) {
        return 0;
    }
    for (int i = 0; i < VM_AREAS; i++) {
        vm->area[i] = (struct vm_area){ 0 };
    }
    vm->pd = pd_create();
    if (!vm->pd) {
        kfree(vm);
        return 0;
    }
    swap_add(vm);
    return vm;
}

int vm_add(struct vm *vm, int slot, const struct vm_area *want) {
    struct vm_area a = *want;
    a.start = PAGE_DOWN(a.start);
    for (int i = 0; i < VM_AREAS; i++) {
        const struct vm_area *b = &vm->area[i];
        if (a.start < PAGE_UP(b->end) && b->start < PAGE_UP(a.end)) {
            return VM_OVERLAP;                     /* 一頁只能屬於一段：權限、帳與內容都是一頁算一次 */
        }
    }
    if (pmm_promise(pages_of(&a)) != 0) {
        return VM_NO_MEMORY;
    }
    if (a.file) file_hold(a.file);                 /* 之後 fd 關掉也沒關係，檔案也刪不掉（-EBUSY）*/
    uint32_t irq = irq_save();                     /* pid 0 載入程式時中斷是開著的：別人這時可能沿著這張表挑頁 */
    vm->area[slot] = a;
    irq_restore(irq);
    return 0;
}

static struct mutex load_lock;                     /* 誰在用 load_buf。順序：f->pos → load_lock → fat_lock */
static uint8_t load_buf[PAGE_SIZE];

/* 檔案的一頁先讀到 kernel 這裡：讀硬碟可能要睡，那時頁框還沒配、也還沒映射，讀失敗就什麼都不用收。
 *  這一頁和檔案有關的只有 [lo, hi)，前後補 0：.bss 常常和 .data 的尾巴在同一頁 */
static int load_page(const struct vm_area *a, uint32_t virt) {
    uint32_t lo = a->data > virt ? a->data : virt;
    uint32_t hi = a->data_end < virt + PAGE_SIZE ? a->data_end : virt + PAGE_SIZE;
    for (uint32_t i = 0; i < PAGE_SIZE; i++) load_buf[i] = 0;
    return file_read_at(a->file, a->off + (lo - a->data), load_buf + (lo - virt), hi - lo) == (int)(hi - lo) ? 0 : VM_IO;
}

/* 剛弄進來的頁先算「用過」：不然還沒輪到那條指令重做，下一次騰位子就挑到它 */
static uint32_t prot_of(const struct vm_area *a) {
    return PG_USER | PG_ACCESSED | (a->flags & VM_WRITE ? PG_WRITE : 0) | (a->flags & VM_SHARED ? PG_SHARED : 0);
}

static int fill_page(struct vm *vm, const struct vm_area *a, uint32_t virt, const uint32_t *from) {
    uint32_t irq = irq_save();                     /* 映射好、還沒填好的時候不能被看到 */
    uint32_t frame = pmm_alloc_promised();
    int r = VM_NO_MEMORY;                          /* 答應過的一定有；下面那個是 page table 要的頁框 */
    if (frame && pd_map(vm->pd, virt, frame, PG_USER | PG_WRITE) != 0) {
        pmm_put_back(frame);                       /* 這 4 MB 還沒有 page table，而且 4 MB 以下已經沒有頁框可以放它 */
    } else if (frame) {
        uint32_t *w = (uint32_t *)virt;            /* 經過使用者的虛擬位址寫：頁框在 4 MB 以上，不能拿實體位址當指標 */
        for (uint32_t i = 0; i < PAGE_SIZE / 4; i++) w[i] = from ? from[i] : 0;   /* 不清的話，上一個行程留在裡面的東西就給人看到了 */
        r = pd_map(vm->pd, virt, frame, prot_of(a));   /* 填好了才換成真正的權限：CR0.WP 開著，kernel 也寫不進唯讀的頁 */
    }
    irq_restore(irq);
    return r;
}

/* Step 36：搬到硬碟上的一頁讀回來。那一格只有自己指著：用掉一個頁框、空出一格，承諾不變。
 *  fork 之後還有別人指著：這是自己的那一份複本，兌現 fork 時答應的那一頁 */
static int bring_back(struct vm *vm, const struct vm_area *a, uint32_t virt, uint32_t pte) {
    uint32_t irq = irq_save();
    int mine = !swap_shared(pte), r = VM_NO_MEMORY;
    uint32_t frame = mine ? pmm_take_user_frame() : pmm_alloc_promised();
    if (frame && swap_load(pte, frame) != 0) {
        if (mine) pmm_free_frame(frame);
        else      pmm_put_back(frame);
        r = VM_IO;
    } else if (frame) {
        pd_set(vm->pd, virt, frame | prot_of(a) | PG_PRESENT);
        swap_drop(pte);
        r = 0;
    }
    irq_restore(irq);
    return r;
}

static const struct vm_area *find(const struct vm *vm, uint32_t virt, int write) {
    for (int i = 0; vm && i < VM_AREAS; i++) {
        const struct vm_area *a = &vm->area[i];
        if (virt >= a->start && virt < PAGE_UP(a->end)) return write && !(a->flags & VM_WRITE) ? 0 : a;
    }
    return 0;
}

int vm_allows(const struct vm *vm, uint32_t virt, int write) {
    return find(vm, virt, write) != 0;
}

/* 這一頁還是沒有，而且它屬於的那一段還是剛才那一段 */
static int still_missing(const struct vm *vm, uint32_t virt, const struct vm_area *was) {
    const struct vm_area *a = find(vm, virt, 0);
    return a && a->start == was->start && a->file == was->file && a->data == was->data && !(pd_lookup(vm->pd, virt) & PG_PRESENT);
}

/* 回 0 是「值得再試一次」，不一定是弄好了：呼叫的人要再看一次 PTE */
int vm_fault(struct vm *vm, uint32_t virt, int write) {
    virt = PAGE_DOWN(virt);
    const struct vm_area *a = find(vm, virt, write);
    if (!a) {
        return VM_NOT_MINE;                        /* 先查完才配頁 */
    }
    uint32_t pte = pd_lookup(vm->pd, virt);
    int from_file = a->file && virt < a->data_end && virt + PAGE_SIZE > a->data;
    if ((pte & PG_SWAPPED) || from_file) {
        klock_need();                              /* Step 43：硬碟、swap、檔案都還是大鎖保護的。只有「給一頁全 0 的」不用 */
        pte = pd_lookup(vm->pd, virt);
    }
    if (!(pte & PG_PRESENT) && (pte & PG_SWAPPED)) {
        return bring_back(vm, a, virt, pte);
    }
    if (!from_file) {
        return fill_page(vm, a, virt, 0);
    }
    /* Step 49：下面會睡兩次（等 load_lock、等硬碟），那時別條可能把這一頁弄進來了，也可能把這一段 munmap 掉、檔案都放開了。
     *  所以睡之前抄下這一段、自己拿一份檔案的參考；每次醒來重新看一次。不對就什麼都不做：回去重做那條指令，該怎樣就怎樣 */
    const struct vm_area was = *a;
    file_hold(was.file);
    mutex_lock(&load_lock);
    int r = still_missing(vm, virt, &was) ? load_page(&was, virt) : 0;
    if (r == 0 && still_missing(vm, virt, &was)) r = fill_page(vm, &was, virt, (const uint32_t *)load_buf);
    mutex_unlock(&load_lock);
    file_put(was.file);
    return r;
}

/* 一段拿掉：還沒兌現的承諾不要了、檔案少一個人用。頁框由呼叫的人還；要先數再還 */
static void forget(struct vm_area *a, uint32_t unused) {
    pmm_unpromise(unused);
    if (a->file) file_put(a->file);
    *a = (struct vm_area){ 0 };
}

/* 從 USER_MMAP_LOW 往上，第一個放得下的空隙；沒有回 0 */
static uint32_t find_gap(const struct vm *vm, uint32_t len) {
    uint32_t at = USER_MMAP_LOW;
    for (int i = 0; i < VM_AREAS; i++) {
        const struct vm_area *a = &vm->area[i];
        if (at >= USER_SPACE_END || len > USER_SPACE_END - at) {   /* 最後一段貼著尾巴的話，空一頁就超過了 */
            return 0;
        }
        if (at < PAGE_UP(a->end) + PAGE_SIZE && a->start < at + len + PAGE_SIZE) {
            at = PAGE_UP(a->end) + PAGE_SIZE;      /* 撞到這一段：移到它後面，從頭再看一次。前後都空一頁：執行緒的堆疊用超過會 #PF（Step 49）*/
            i = -1;
        }
    }
    return at;
}

int32_t vm_mmap(struct vm *vm, struct file *f, uint32_t size, uint32_t len, uint32_t flags) {
    int slot = VM_MAPS;
    if (len == 0 || (flags & ~(uint32_t)MAP_SHARED) || (f && flags)) {
        return -EINVAL;                            /* 共用又寫得回檔案的映射要有 page cache，我們沒有 */
    }
    while (slot < VM_AREAS && vm->area[slot].end) slot++;
    uint32_t at = slot < VM_AREAS && len <= USER_SPACE_END - USER_MMAP_LOW ? find_gap(vm, PAGE_UP(len)) : 0;
    if (!at) {
        return -ENOMEM;
    }
    struct vm_area a = { .start = at, .end = at + len, .flags = VM_WRITE | (flags ? VM_SHARED : 0),
                         .file = f, .data = at, .data_end = at + (size < len ? size : len), .off = 0 };
    /* 共用的頁不會被搬走。所以只給真的空著的頁框，而且之後還要留一些讓別人的頁輪流用（Step 36）*/
    if (flags && pmm_free_count() + swap_free_slots() < pmm_promised() + pages_of(&a) + 2 * PMM_LOW_KEEP) {
        return -ENOMEM;                            /* 全部搬走也不夠：先說，不要搬了一大堆才發現 */
    }
    while (flags && swap_total() && pmm_free_count() < pages_of(&a) + 2 * PMM_LOW_KEEP) {
        if (swap_make_room() != 0) {
            return -ENOMEM;
        }
    }
    if (vm_add(vm, slot, &a) != 0) {
        return -ENOMEM;
    }
    /* page table 現在就配好（每 4 MB 一張）：它不在答應的頁數裡，等 #PF 時才發現沒有頁框可以放它，就說不出口了。
     * 共用的連頁也現在就配：等到 fork 之後才配，父子就各配各的，誰也看不到誰 */
    int e = 0;
    for (uint32_t v = at; e == 0 && v < at + len; v += PAGE_SIZE) {
        if (v == at || (v & (LARGE_REGION - 1)) == 0) e = pd_table(vm->pd, v);
        if (e == 0 && flags) e = vm_fault(vm, v, 1);
    }
    if (e != 0) {
        vm_munmap(vm, at);
        return -ENOMEM;
    }
    return (int32_t)at;
}

int32_t vm_munmap(struct vm *vm, uint32_t addr) {
    for (int i = VM_MAPS; i < VM_AREAS; i++) {
        struct vm_area *a = &vm->area[i];
        if (a->end && a->start == addr) {
            uint32_t irq = irq_save();
            forget(a, drop_pages(vm, a));
            irq_restore(irq);
            return 0;
        }
    }
    return -EINVAL;
}

/* 上限在堆疊那一段之前再空 64 KB（elf.h）：堆疊用超過時碰到的是沒答應過的位址，不是 heap 的資料。
 *  loader 也用同一個上限檢查程式段，所以 break 一開始就不會超過它。 */
int32_t vm_sbrk(struct vm *vm, uint32_t n) {
    struct vm_area *h = &vm->area[VM_HEAP];
    uint32_t old = h->end;
    if (n > USER_HEAP_LIMIT - old || pmm_promise((PAGE_UP(old + n) - PAGE_UP(old)) / PAGE_SIZE) != 0) {
        return -ENOMEM;
    }
    h->end = old + n;
    return (int32_t)old;
}

struct vm *vm_fork(const struct vm *from) {
    uint32_t need = copies(from);
    if (pmm_promise(need) != 0) {
        return 0;
    }
    struct vm *vm = kmalloc(sizeof *vm);
    if (vm) {
        *vm = *from;
        vm->pd = pd_fork(from->pd);
    }
    if (!vm || !vm->pd) {
        kfree(vm);
        pmm_unpromise(need);
        return 0;
    }
    for (int i = 0; i < VM_AREAS; i++) {
        if (vm->area[i].file) file_hold(vm->area[i].file);
    }
    swap_add(vm);
    return vm;
}

void vm_close_files(struct vm *vm) {
    for (int i = 0; i < VM_AREAS; i++) {
        if (vm->area[i].file) file_put(vm->area[i].file);
        vm->area[i].file = 0;
    }
}

void vm_destroy(struct vm *vm) {
    uint32_t irq = irq_save();
    swap_remove(vm);
    for (int i = 0; i < VM_AREAS; i++) forget(&vm->area[i], drop_pages(vm, &vm->area[i]));
    pd_destroy(vm->pd);                            /* 剩下 page table 與 page directory */
    irq_restore(irq);
    kfree(vm);
}
