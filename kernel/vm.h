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
#include "lock.h"

#define VM_WRITE     1u          /* 可寫 */
#define VM_SHARED    2u          /* fork 之後父子看到同一份；登記時就全部配好（Step 35）*/

#define VM_DEVICE    4u          /* 頁框是別人的：裝置的記憶體（Step 52）、shm 的（Step 55）。登記時就映射好，不算進答應的頁，也不會被搬走 */

#define VM_HEAP      0           /* 固定的格子：heap（終點就是 break）、堆疊，再來是每個 ELF 段一格 */
#define VM_STACK     1
#define VM_SEGMENTS  2
#define VM_MAPS      (VM_SEGMENTS + 8)      /* mmap 給的（Step 35）*/
#define VM_AREAS     (VM_MAPS + 24)        /* Step 49：執行緒的堆疊也是一段一段的，從 8 格加到 24 格 */

struct vm_area {
    uint32_t start, end;         /* [start, end)；一樣就是空的。start 對齊一頁，end 不用（break 可以在一頁的中間）*/
    uint32_t flags;
    struct file *file;           /* Step 35：[data, data_end) 的內容是這個檔案從 off 起的那一段；0 = 沒有檔案 */
    uint32_t data, data_end;     /* 其他地方都是 0：.bss、檔尾之後、一塊空的記憶體 */
    uint32_t off;
};

struct vm {
    uint32_t pd;                 /* page directory 的實體位址 = 這個行程的 CR3 */
    struct spinlock lock;        /* 下面的表與 page table：幾條執行緒可能同時在補頁、長 heap（Step 50）*/
    struct vm_area area[VM_AREAS];
    struct vm *next;             /* 全部的位址空間串在一起，挑要搬走的頁時沿著它走（swap.c；Step 36）*/
};

#define USER_MMAP_LOW 0x50000000u               /* mmap 從這裡往上找位子（Step 35）*/

#define VM_OVERLAP    (-1)       /* 和別的一段用到同一頁 */
#define VM_NO_MEMORY  (-2)       /* 答應不起：會超過空的頁框 */
#define VM_NOT_MINE   (-3)       /* 不在任何一段裡，或那一段不能寫 */
#define VM_IO         (-4)       /* 是檔案的一頁，但是硬碟讀不出來 */

struct vm *vm_create(void);                     /* 一段都沒有的位址空間；沒記憶體回 0 */
int  vm_add(struct vm *vm, int slot, const struct vm_area *a);   /* 登記一段（start 會往下對齊一頁）：先答應下來；有檔案就多拿一份參考。0 或上面的負數 */
int  vm_busy(const struct vm *vm);               /* 是我的，而且還有別條執行緒：要拿走或換掉一頁，得先叫別顆停（task_stop；Step 50）*/
int  vm_allows(struct vm *vm, uint32_t virt, int write);   /* virt 在登記過的範圍裡、可以這樣用嗎（Step 36）*/
int  vm_fault(struct vm *vm, uint32_t virt, int write);   /* 碰到還沒有頁框的 virt：在登記過的範圍裡就配一頁、填好內容。0 或負數；檔案的頁可能要睡 */
int32_t vm_sbrk(struct vm *vm, uint32_t n);     /* break 往上推 n bytes：只答應，不配。回傳原本的 break，或 -ENOMEM（什麼都沒變）*/
int32_t vm_mmap(struct vm *vm, struct file *f, uint32_t size, uint32_t len, uint32_t flags);   /* f = 0：空的記憶體；size 是檔案的大小。回傳位址或 -errno */
int32_t vm_map_device(struct vm *vm, struct file *f, uint32_t phys, uint32_t len);   /* 裝置的記憶體，從 phys 起；f 是代表那個裝置的 fd（Step 52）*/
int32_t vm_map_shm(struct vm *vm, struct file *f, uint32_t len);                     /* f 是 shm 的 fd（Step 55）*/
int  vm_room_to_pin(uint32_t pages);            /* 騰得出 pages 個不會再被搬走的頁框嗎：0 或 VM_NO_MEMORY（Step 55）*/
int32_t vm_munmap(struct vm *vm, uint32_t addr);   /* addr 是 mmap 給的起點：整段拿掉。0 或 -EINVAL */
struct vm *vm_fork(struct vm *from);      /* 抄一份：頁框共用（COW），可寫的每一頁再答應一次；不夠回 0 */
void vm_close_files(struct vm *vm);             /* 行程結束了，不會再讀檔案：對到的檔案現在就放開，不等 wait（Step 35）*/
void vm_destroy(struct vm *vm);                 /* 還掉頁框、page table 與沒用到的承諾 */

#endif /* VM_H */
