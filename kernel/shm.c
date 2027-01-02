/* =============================================================================
 * shm.c — 共用記憶體（Step 55）
 * =============================================================================
 *  mmap 的 MAP_SHARED 只有 fork 出來的父子才看得到同一份：那些頁框記在位址空間裡，exec 換掉位址空間就沒有了。
 *  這裡的頁框記在一個物件裡，物件用 fd 拿著：fd 會跟著過 exec，所以兩個不同的程式也能看到同一份。
 *
 *  對 page table 來說，這些頁框和顯示記憶體一樣是「別人的」（PG_DEVICE）：映射不數它、不搬走它、拿掉映射時不還它。
 *  什麼時候還，只看物件還有沒有人拿著：fd 算一個人，每一段映射也算一個人（file.h 的 refs）。
 * ========================================================================== */

#include "shm.h"
#include "heap.h"
#include "io.h"
#include "paging.h"
#include "pmm.h"
#include "syscall_nr.h"
#include "vm.h"

#define SHM_MAX (16u << 20)

int shm_create(uint32_t size, struct shm **out) {
    if (size == 0 || size > SHM_MAX) {
        return -EINVAL;
    }
    uint32_t pages = (size + PAGE_SIZE - 1) / PAGE_SIZE;
    struct shm *s = kmalloc(sizeof *s + pages * sizeof s->frame[0]);
    if (!s) {
        return -ENOMEM;
    }
    *s = (struct shm){ .size = size };
    if (vm_room_to_pin(pages) != 0 || pmm_promise(pages) != 0) {
        kfree(s);
        return -ENOMEM;
    }
    for (; s->pages < pages; s->pages++) {
        uint32_t irq = irq_save(), frame = pmm_alloc_promised();
        if (frame) {
            uint32_t *w = paging_window(frame);
            for (uint32_t i = 0; i < PAGE_SIZE / 4; i++) w[i] = 0;   /* 上一個行程留下的東西不能給人看到 */
        }
        irq_restore(irq);
        if (!frame) {
            pmm_unpromise(pages - s->pages);
            shm_free(s);
            return -ENOMEM;
        }
        s->frame[s->pages] = frame;
    }
    *out = s;
    return 0;
}

void shm_free(struct shm *s) {
    for (uint32_t i = 0; i < s->pages; i++) pmm_free_frame(s->frame[i]);
    kfree(s);
}
