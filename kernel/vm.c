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
#include "process.h"
#include "shm.h"
#include "swap.h"
#include "syscall_nr.h"
#include "task.h"

#define PAGE_DOWN(v)  ((v) & ~(PAGE_SIZE - 1))
#define PAGE_UP(v)    PAGE_DOWN((v) + PAGE_SIZE - 1)
#define LARGE_REGION  0x400000u                    /* 一張 page table 管 4 MB */

/* 【兩條執行緒】（Step 50）補頁與 sbrk 不拿大鎖，所以同一個位址空間有自己的一把 vm->lock：看表、改表的時候拿著。
 *  它排在大鎖後面：拿著它的時候才發現要大鎖就來不及了，所以要硬碟、要騰位子的都先做，拿到鎖之後再看一次。
 *  它只管「多出來」的：補一頁、長 heap。「拿走」或「換掉」一頁，還要別顆的 TLB 忘掉，那是大鎖加 task_stop（vm_busy）；
 *  那時別條都停在門外，手上也不會有這一把，所以整個位址空間都是自己的 */
static uint32_t hold(struct vm *vm) {
    uint32_t irq = irq_save();
    spin_lock(&vm->lock);
    return irq;
}

static void let_go(struct vm *vm, uint32_t irq) {
    spin_unlock(&vm->lock);
    irq_restore(irq);
}

int vm_busy(const struct vm *vm) {
    return vm && vm == task_vm(task_current()) && task_current()->proc->threads > 1;
}

static uint32_t pages_of(const struct vm_area *a) {
    return (PAGE_UP(a->end) - a->start) / PAGE_SIZE;
}

/* 登記這一段要答應幾頁。裝置的記憶體不用頁框 */
static uint32_t to_promise(const struct vm_area *a) {
    return a->flags & VM_DEVICE ? 0 : pages_of(a);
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
    *vm = (struct vm){ .lock = { .rank = RANK_VM } };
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
    if (pmm_promise(to_promise(&a)) != 0) {
        return VM_NO_MEMORY;
    }
    if (a.file) file_hold(a.file);                 /* 之後 fd 關掉也沒關係，檔案也刪不掉（-EBUSY）*/
    uint32_t irq = hold(vm);                       /* 別條可能正在看這張表，看到寫一半的就認錯段了；別人也可能沿著它挑頁 */
    vm->area[slot] = a;
    let_go(vm, irq);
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

static const struct vm_area *find(const struct vm *vm, uint32_t virt, int write) {
    for (int i = 0; i < VM_AREAS; i++) {
        const struct vm_area *a = &vm->area[i];
        if (virt >= a->start && virt < PAGE_UP(a->end)) return write && !(a->flags & VM_WRITE) ? 0 : a;
    }
    return 0;
}

/* virt 屬於哪一段、現在的 PTE，一起抄出來。不屬於誰就回 0 */
static int look(struct vm *vm, uint32_t virt, int write, struct vm_area *a, uint32_t *pte) {
    uint32_t irq = hold(vm);
    const struct vm_area *f = find(vm, virt, write);
    if (f) {
        *a = *f;
        *pte = pd_lookup(vm->pd, virt);
    }
    let_go(vm, irq);
    return f != 0;
}

int vm_allows(struct vm *vm, uint32_t virt, int write) {
    struct vm_area a;
    uint32_t pte;
    return vm && look(vm, virt, write, &a, &pte);
}

/* 這一頁還是沒有，而且它屬於的那一段還是剛才那一段。拿著 vm->lock */
static int still_missing(const struct vm *vm, uint32_t virt, const struct vm_area *was) {
    const struct vm_area *a = find(vm, virt, 0);
    return a && a->start == was->start && a->file == was->file && a->data == was->data && !(pd_lookup(vm->pd, virt) & PG_PRESENT);
}

/* 在窗口裡填好一頁，最後才放上去（Step 50）。先映射再填的話，別條執行緒會讀到上一個行程留在裡面的東西。
 *  填的時候沒有拿鎖，所以放上去之前再看一次：別條先放好了就把自己這一頁還回去 */
static int fill_page(struct vm *vm, const struct vm_area *was, uint32_t virt, const uint32_t *from) {
    if (pd_table(vm->pd, virt) != 0) {             /* 程式、heap 與堆疊在同一個 4 MB，載入時就配好了；mmap 的在 vm_mmap 就配好了。所以兩條同時走到這裡時，它一定已經有了 */
        return VM_NO_MEMORY;                       /* 這 4 MB 還沒有 page table，而且 4 MB 以下已經沒有頁框可以放它 */
    }
    uint32_t irq = irq_save(), frame = pmm_alloc_promised();
    if (!frame && vm_busy(vm)) {                   /* 答應過的一定有，除非另一條也正在補這一頁，先拿走了。等它做完再看 */
        klock_need();
        task_stop(vm);
        task_stop(0);
        if (pd_lookup(vm->pd, virt) & PG_PRESENT) {
            irq_restore(irq);
            return 0;
        }
        frame = pmm_alloc_promised();
    }
    if (!frame) {
        irq_restore(irq);
        return VM_NO_MEMORY;
    }
    uint32_t *w = paging_window(frame);
    for (uint32_t i = 0; i < PAGE_SIZE / 4; i++) w[i] = from ? from[i] : 0;   /* 不清的話，上一個行程留在裡面的東西就給人看到了 */
    race_window();
    spin_lock(&vm->lock);
    int mine = still_missing(vm, virt, was);
    if (mine) pd_map(vm->pd, virt, frame, prot_of(was));
    spin_unlock(&vm->lock);
    if (!mine) pmm_put_back(frame);
    irq_restore(irq);
    return 0;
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

/* 回 0 是「值得再試一次」，不一定是弄好了：呼叫的人要再看一次 PTE */
int vm_fault(struct vm *vm, uint32_t virt, int write) {
    struct vm_area was;
    uint32_t pte;
    int from_file;
    virt = PAGE_DOWN(virt);
    for (;;) {
        if (!vm || !look(vm, virt, write, &was, &pte)) {
            return VM_NOT_MINE;                    /* 先查完才配頁 */
        }
        from_file = was.file && virt < was.data_end && virt + PAGE_SIZE > was.data;
        if (!((pte & PG_SWAPPED) || from_file) || klock_mine()) {
            break;
        }
        klock_need();                              /* Step 43：硬碟、swap、檔案都還是大鎖保護的。只有「給一頁全 0 的」不用。等過了，所以從頭再看 */
    }
    if (pte & PG_PRESENT) {
        return 0;                                  /* 別條剛弄好 */
    }
    if (pte & PG_SWAPPED) {
        return bring_back(vm, &was, virt, pte);
    }
    if (!from_file) {
        return fill_page(vm, &was, virt, 0);
    }
    /* Step 49：下面會睡兩次（等 load_lock、等硬碟），那時別條可能把這一頁弄進來了，也可能把這一段 munmap 掉、檔案都放開了。
     *  所以自己拿一份檔案的參考；醒來拿抄下來的那一段去比（fill_page 放上去之前再比一次）。不對就什麼都不做：回去重做那條指令，該怎樣就怎樣 */
    file_hold(was.file);
    mutex_lock(&load_lock);
    uint32_t irq = hold(vm);
    int missing = still_missing(vm, virt, &was);
    let_go(vm, irq);
    int r = missing ? load_page(&was, virt) : 0;
    if (r == 0 && missing) r = fill_page(vm, &was, virt, (const uint32_t *)load_buf);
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

/* len bytes 放得下的位子：哪一格、從哪裡起。沒有回 0 */
static uint32_t find_place(const struct vm *vm, uint32_t len, int *slot) {
    *slot = VM_MAPS;
    while (*slot < VM_AREAS && vm->area[*slot].end) ++*slot;
    return *slot < VM_AREAS && len <= USER_SPACE_END - USER_MMAP_LOW ? find_gap(vm, PAGE_UP(len)) : 0;
}

/* page table 現在就配好（每 4 MB 一張）：它不在答應的頁數裡，等 #PF 時才發現沒有頁框可以放它，就說不出口了。
 *  Step 50：而且要在登記之前。登記了，別條就能在那裡 #PF，兩顆會同時各配一張 */
static int add_tables(struct vm *vm, uint32_t at, uint32_t len) {
    for (uint32_t v = at; v < at + len; v = (v & ~(LARGE_REGION - 1)) + LARGE_REGION) {
        if (pd_table(vm->pd, v) != 0) return -1;
    }
    return 0;
}

/* 頁框是別人的：第 i 頁在 frames[i]，沒有表的話是從 phys 起連續的一段 */
static int32_t map_fixed(struct vm *vm, struct file *f, const uint32_t *frames, uint32_t phys, uint32_t len) {
    int slot;
    uint32_t at = find_place(vm, len, &slot);
    if (!at || add_tables(vm, at, len) != 0) {
        return -ENOMEM;
    }
    for (uint32_t i = 0; i * PAGE_SIZE < len; i++) {           /* 先映射、再登記：登記了還沒映射，別條在那裡 #PF 會拿到一頁 RAM */
        pd_map(vm->pd, at + i * PAGE_SIZE, frames ? frames[i] : phys + i * PAGE_SIZE, PG_USER | PG_WRITE | PG_SHARED | PG_DEVICE);
    }
    struct vm_area a = { .start = at, .end = at + len, .flags = VM_WRITE | VM_SHARED | VM_DEVICE, .file = f };
    vm_add(vm, slot, &a);                          /* 位子剛找過，答應 0 頁：不會失敗 */
    return (int32_t)at;
}

int32_t vm_map_device(struct vm *vm, struct file *f, uint32_t phys, uint32_t len) { return map_fixed(vm, f, 0, phys, len); }
int32_t vm_map_shm(struct vm *vm, struct file *f, uint32_t len)                   { return map_fixed(vm, f, f->shm->frame, 0, len); }

/* 共用的頁不會被搬走。所以只給真的空著的頁框，而且之後還要留一些讓別人的頁輪流用（Step 36）*/
int vm_room_to_pin(uint32_t pages) {
    if (pmm_free_count() + swap_free_slots() < pmm_promised() + pages + 2 * PMM_LOW_KEEP) {
        return VM_NO_MEMORY;                       /* 全部搬走也不夠：先說，不要搬了一大堆才發現 */
    }
    while (swap_total() && pmm_free_count() < pages + 2 * PMM_LOW_KEEP) {
        if (swap_make_room() != 0) {
            return VM_NO_MEMORY;
        }
    }
    return 0;
}

int32_t vm_mmap(struct vm *vm, struct file *f, uint32_t size, uint32_t len, uint32_t flags) {
    int slot;
    if (len == 0 || (flags & ~(uint32_t)MAP_SHARED) || (f && flags)) {
        return -EINVAL;                            /* 共用又寫得回檔案的映射要有 page cache，我們沒有 */
    }
    uint32_t at = find_place(vm, len, &slot);
    if (!at) {
        return -ENOMEM;
    }
    struct vm_area a = { .start = at, .end = at + len, .flags = VM_WRITE | (flags ? VM_SHARED : 0),
                         .file = f, .data = at, .data_end = at + (size < len ? size : len), .off = 0 };
    if (flags && vm_room_to_pin(pages_of(&a)) != 0) {
        return -ENOMEM;
    }
    if (add_tables(vm, at, len) != 0 || vm_add(vm, slot, &a) != 0) {
        return -ENOMEM;
    }
    int e = 0;
    for (uint32_t v = at; flags && e == 0 && v < at + len; v += PAGE_SIZE) {
        e = vm_fault(vm, v, 1);                    /* 共用的連頁也現在就配：等到 fork 之後才配，父子就各配各的，誰也看不到誰 */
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
            struct file *f = a->file;
            if (f) file_hold(f);                   /* 真的關檔案留到最後：那時別條都停著，不能做別的事 */
            if (vm_busy(vm)) task_stop(vm);        /* 頁框還掉之後，別顆的 TLB 還記得它的話，就寫得進別人的頁（Step 50）*/
            forget(a, drop_pages(vm, a));
            task_stop(0);
            irq_restore(irq);
            if (f) file_put(f);
            return 0;
        }
    }
    return -EINVAL;
}

/* 上限在堆疊那一段之前再空 64 KB（elf.h）：堆疊用超過時碰到的是沒答應過的位址，不是 heap 的資料。
 *  loader 也用同一個上限檢查程式段，所以 break 一開始就不會超過它。 */
int32_t vm_sbrk(struct vm *vm, uint32_t n) {
    struct vm_area *h = &vm->area[VM_HEAP];
    for (;;) {
        uint32_t old = h->end, need = (PAGE_UP(old + n) - PAGE_UP(old)) / PAGE_SIZE;
        if (n > USER_HEAP_LIMIT - old || pmm_promise(need) != 0) {   /* 答應的時候可能要等大鎖，所以在拿 vm->lock 之前 */
            return -ENOMEM;
        }
        race_window();
        uint32_t irq = hold(vm);
        int same = h->end == old;                  /* Step 50：別條也在長的話，從它長完的地方再來一次 */
        if (same) h->end = old + n;
        let_go(vm, irq);
        if (same) {
            return (int32_t)old;
        }
        pmm_unpromise(need);
    }
}

static struct vm *copy_of(struct vm *from) {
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

/* 有別條執行緒的話先叫它們停（Step 50）：可寫的頁要改成唯讀，它們的 TLB 還記得可寫的，寫進去的子行程就看到了 */
struct vm *vm_fork(struct vm *from) {
    uint32_t irq = irq_save();
    if (vm_busy(from)) task_stop(from);
    struct vm *vm = copy_of(from);
    task_stop(0);
    irq_restore(irq);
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
