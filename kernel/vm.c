/* =============================================================================
 * vm.c — VMA 與「用到才配頁」（Step 34）
 * =============================================================================
 *
 * 【#PF 時先問「是不是你的」，再配頁】順序反過來，任何野指標都會變成合法的記憶體。
 *
 * 【不多答應】kernel 記一個數字：答應了、還沒配的頁有幾頁（pmm.c 的 promised），它不能超過空的頁框。
 *  所以 sbrk 成功之後，寫的時候一定配得到；配不到的事在 sbrk、fork 的當下就用 -12 說清楚。
 *  一頁「算不算答應過」只看它在不在可寫的段裡，帳是這樣走的：
 *      vm_add、vm_sbrk   可寫的 n 頁                                    +n
 *      vm_fault、COW     兌現一頁（pmm_alloc_promised）                 −1
 *      vm_fork           子行程可能把每一頁可寫的都寫過一遍             +全部可寫的頁
 *      vm_destroy        這個行程的全部可寫頁，扣掉它真的還回來的頁框   −差額
 *  唯讀的段（text）沒有人會寫、fork 之後永遠共用，不用答應；載入時直接配好。
 * ========================================================================== */

#include "vm.h"
#include "elf.h"
#include "heap.h"
#include "io.h"
#include "paging.h"
#include "pmm.h"
#include "syscall_nr.h"
#include "task.h"

#define PAGE_DOWN(v)  ((v) & ~(PAGE_SIZE - 1))
#define PAGE_UP(v)    PAGE_DOWN((v) + PAGE_SIZE - 1)

static uint32_t pages_of(const struct vm_area *a) {
    return (PAGE_UP(a->end) - a->start) / PAGE_SIZE;
}

/* 可寫的頁一共幾頁：這個行程最多會用掉這麼多頁框（不算 text 與 page table）*/
static uint32_t writable_pages(const struct vm *vm) {
    uint32_t n = 0;
    for (int i = 0; i < VM_AREAS; i++) {
        if (vm->area[i].flags & VM_WRITE) n += pages_of(&vm->area[i]);
    }
    return n;
}

struct vm *vm_create(void) {
    struct vm *vm = kmalloc(sizeof *vm);
    if (!vm) {
        return 0;
    }
    for (int i = 0; i < VM_AREAS; i++) {
        vm->area[i] = (struct vm_area){ 0, 0, 0 };
    }
    vm->pd = pd_create();
    if (!vm->pd) {
        kfree(vm);
        return 0;
    }
    return vm;
}

int vm_add(struct vm *vm, int slot, uint32_t start, uint32_t end, uint32_t flags) {
    struct vm_area a = { PAGE_DOWN(start), end, flags };
    for (int i = 0; i < VM_AREAS; i++) {
        const struct vm_area *b = &vm->area[i];
        if (a.start < PAGE_UP(b->end) && b->start < PAGE_UP(a.end)) {
            return VM_OVERLAP;                     /* 一頁只能屬於一段：權限與帳都是一頁算一次 */
        }
    }
    if ((flags & VM_WRITE) && pmm_promise(pages_of(&a)) != 0) {
        return VM_NO_MEMORY;
    }
    vm->area[slot] = a;
    return 0;
}

int vm_fault(uint32_t virt, int write) {
    struct vm *vm = task_current()->vm;
    const struct vm_area *a = 0;
    virt = PAGE_DOWN(virt);
    for (int i = 0; vm && i < VM_AREAS && !a; i++) {
        if (virt >= vm->area[i].start && virt < PAGE_UP(vm->area[i].end)) a = &vm->area[i];
    }
    if (!a || (write && !(a->flags & VM_WRITE))) {
        return VM_NOT_MINE;                        /* 先查完才配頁 */
    }
    uint32_t irq = irq_save();                     /* 映射好、還沒清 0 的時候不能被看到 */
    uint32_t frame = a->flags & VM_WRITE ? pmm_alloc_promised() : 0;
    if (!frame) {
        irq_restore(irq);
        return VM_NO_MEMORY;                       /* 答應過的一定有；走到這裡是唯讀的段缺了一頁，載入時就該配好 */
    }
    if (pd_map(vm->pd, virt, frame, PG_USER | PG_WRITE) != 0) {
        pmm_put_back(frame);                       /* 這 4 MB 還沒有 page table，而且 4 MB 以下已經沒有頁框可以放它 */
        irq_restore(irq);
        return VM_NO_MEMORY;
    }
    uint32_t *w = (uint32_t *)virt;                /* 經過使用者的虛擬位址清 0：頁框在 4 MB 以上，不能拿實體位址當指標 */
    for (uint32_t i = 0; i < PAGE_SIZE / 4; i++) w[i] = 0;   /* 不清的話，上一個行程留在裡面的東西就給人看到了 */
    irq_restore(irq);
    return 0;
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
    uint32_t need = writable_pages(from);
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
    return vm;
}

/* 可寫的頁裡，拆掉之後頁框真的會還回來的有幾頁：沒配過的不算，還有別的行程在用的也不算。
 *  照 VMA 表數，不看 PTE 可不可寫：載入到一半失敗時，text 的頁還是可寫的，那幾頁沒有答應過 */
static uint32_t frames_back(const struct vm *vm) {
    uint32_t n = 0;
    for (int i = 0; i < VM_AREAS; i++) {
        const struct vm_area *a = &vm->area[i];
        for (uint32_t v = a->start; (a->flags & VM_WRITE) && v < PAGE_UP(a->end); v += PAGE_SIZE) {
            uint32_t pte = pd_lookup(vm->pd, v);
            n += (pte & PG_PRESENT) && !pmm_frame_shared(PAGE_DOWN(pte));
        }
    }
    return n;
}

void vm_destroy(struct vm *vm) {
    uint32_t irq = irq_save();                     /* 數頁、還頁、改帳是同一件事：中間別的行程也可能放掉同一個共用的頁框 */
    uint32_t unused = writable_pages(vm) - frames_back(vm);
    pd_destroy(vm->pd);
    pmm_unpromise(unused);
    irq_restore(irq);
    kfree(vm);
}
