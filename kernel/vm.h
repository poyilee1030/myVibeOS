/* =============================================================================
 * vm.h — 一個行程的位址空間：答應了哪些位址、哪些已經有頁框（Step 34）
 * =============================================================================
 *  兩份記錄，回答兩個不同的問題：
 *    VMA（struct vm_area）  這一段位址是不是這個程式的、可不可以寫     ← 答應了什麼
 *    page table（vm->pd）   這一頁現在有沒有頁框、是哪一個             ← 真的給了什麼
 *  sbrk 只改前一份。第一次碰到某一頁時 CPU #PF，vm_fault 查前一份、補後一份，回去重做那條指令。
 *
 *  為什麼不直接放在 PCB 裡：行程結束後 PCB 由 schedule 的 reap 先回收，位址空間要等 process_wait 才拆，
 *  而拆的時候還要用這張表算「答應了、沒用到」的有幾頁。所以它自己一塊，PCB 與行程表各有一個指標。
 * ========================================================================== */
#ifndef VM_H
#define VM_H

#include "types.h"

#define VM_WRITE     1u          /* 可寫：每一頁都算「答應過」，不管配了沒 */

#define VM_HEAP      0           /* 固定的格子：heap（終點就是 break）、堆疊，再來是每個 ELF 段一格 */
#define VM_STACK     1
#define VM_SEGMENTS  2
#define VM_AREAS     (VM_SEGMENTS + 8)

struct vm_area {
    uint32_t start, end;         /* [start, end)；一樣就是空的。start 對齊一頁，end 不用（break 可以在一頁的中間）*/
    uint32_t flags;
};

struct vm {
    uint32_t pd;                 /* page directory 的實體位址 = 這個行程的 CR3 */
    struct vm_area area[VM_AREAS];
};

#define VM_OVERLAP    (-1)       /* 和別的一段用到同一頁 */
#define VM_NO_MEMORY  (-2)       /* 答應不起：會超過空的頁框 */
#define VM_NOT_MINE   (-3)       /* 不在任何一段裡，或那一段不能寫 */

struct vm *vm_create(void);                     /* 一段都沒有的位址空間；沒記憶體回 0 */
int  vm_add(struct vm *vm, int slot, uint32_t start, uint32_t end, uint32_t flags);   /* 登記一段；可寫的先答應下來。0 或上面的負數 */
int  vm_fault(uint32_t virt, int write);        /* 目前這個行程碰到還沒有頁框的 virt：在答應過的範圍裡就配一頁清 0。0 或負數 */
int32_t vm_sbrk(struct vm *vm, uint32_t n);     /* break 往上推 n bytes：只答應，不配。回傳原本的 break，或 -ENOMEM（什麼都沒變）*/
struct vm *vm_fork(const struct vm *from);      /* 抄一份：頁框共用（COW），可寫的每一頁再答應一次；不夠回 0 */
void vm_destroy(struct vm *vm);                 /* 還掉頁框、page table 與沒用到的承諾 */

#endif /* VM_H */
