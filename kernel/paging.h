/* =============================================================================
 * paging.h — 分頁（Step 10）的公開介面
 * =============================================================================
 *  打開分頁之後，CPU 發出的每一個位址都是「虛擬位址」，要先查兩層表才變成實體位址：
 *      虛擬位址 = [ 目錄索引 10 bits | 表索引 10 bits | 頁內位移 12 bits ]
 *      CR3 → page directory（1024 個 PDE）→ page table（1024 個 PTE）→ 4 KB 實體頁框
 *  這個模組管那兩層表：建表、映射、解除映射、查表，以及 #PF（14 號例外）的處理。
 * ========================================================================== */
#ifndef PAGING_H
#define PAGING_H

#include "types.h"

/* PDE / PTE 低 12 bits 的旗標（兩種項目共用這三個）*/
#define PG_PRESENT   0x001   /* bit 0 P：這一項有效；0 的話一碰就 #PF */
#define PG_WRITE     0x002   /* bit 1 R/W：1 = 可寫 */
#define PG_USER      0x004   /* bit 2 U/S：1 = ring 3 也能用（Step 14 起，PDE 與 PTE 都要開）*/
#define PG_ACCESSED  0x020   /* bit 5 A：CPU 用到這一頁時自己設成 1（Step 36 拿來挑要搬走的頁）*/
#define PG_NOCACHE   0x010   /* bit 4 PCD：不要快取。裝置的暫存器一定要（Step 30）*/

#define PG_SHARED    0x400   /* bit 10：也是留給作業系統的。1 = 故意共用（mmap 的 MAP_SHARED）：fork 之後照樣可寫，不標 COW（Step 35）*/
#define PG_COW       0x200   /* bit 9：CPU 不看、留給作業系統用。1 = 本來可寫，和別人共用中，寫之前要先複製（Step 26）*/

#define PG_SWAPPED   0x800   /* bit 11，而且 P = 0：這一頁在硬碟的 swap 區，bit 31–12 是第幾格（Step 36，swap.h）*/

#define PG_DEVICE    0x800   /* 同一個位元，而且 P = 1：裝置的記憶體，不是 RAM。不歸 PMM 管，所以不數人數、拿掉時不還（Step 52）*/

#define IDENTITY_LIMIT  0x400000u    /* 一對一映射到這裡為止（4 MB = 一張 page table）*/
#define DEMAND_START    0xD0000000u  /* 需求分頁區：這個範圍裡第一次碰到的頁，#PF handler 當場配一頁 */
#define DEMAND_END      0xE0000000u

void     paging_init(void);                                 /* 建 page directory、一對一映射前 4 MB、開 CR0.PG */
int      map_page(uint32_t virt, uint32_t phys, uint32_t flags);  /* 0 = 成功；-1 = 沒有頁框給 page table */
void     unmap_page(uint32_t virt);                         /* 清掉 PTE 並 invlpg */
uint32_t virt_to_phys(uint32_t virt);                       /* 查兩層表；沒映射回 0xFFFFFFFF */

/* [addr, addr+len) 每一頁 ring 3 都可以用嗎；write = 1 時還要可寫（Step 15；Step 17 起查目前的 CR3；Step 18 加 write）。
 * Step 36：只是問，什麼都不配。「可以用」不代表現在在記憶體裡：可能還沒配、還沒讀進來、或搬到硬碟上了。
 * 要碰的時候一頁一頁來：user_page_in，馬上用。system call 一律走 uaccess.h 的 copy_from_user / copy_to_user。 */
int  user_range_ok(uint32_t addr, uint32_t len, int write);
int  user_page_in(uint32_t addr, int write);                /* 這一頁現在弄進來（write：而且可以寫）；0 或 -1。下一次有人要頁框，它就可能又被搬走 */
int  user_pages_in(uint32_t addr, uint32_t len, int write); /* 整段同時都在（給不能抄到一半睡著的人，最多幾頁）；0 或 -1 */

/* Step 17：每個行程一份 page directory。kernel 的 PDE 共用，使用者區的 PDE 私有。
 *  pd 一律是 page directory 的實體位址（也就是寫進 CR3 的值）；0 代表 kernel 自己那一份。 */
#define USER_SPACE_START 0x40000000u  /* 使用者區：第 256 格 PDE 起 */
#define USER_SPACE_END   0x80000000u  /*           到第 511 格為止 */
uint32_t paging_kernel_pd(void);                            /* kernel 那一份 page directory */
uint32_t paging_current(void);                              /* 目前的 CR3 */
void     paging_flush(void);                              /* 重寫一次 CR3：這一顆的 TLB 整個清掉（Step 42）*/
void     paging_switch(uint32_t pd);                        /* 換 CR3（0 = kernel 那一份）；一樣就不寫 */
uint32_t pd_create(void);                                   /* 新的 page directory：抄 kernel 的 PDE，使用者區全空；沒頁框回 0 */
int      pd_map(uint32_t pd, uint32_t virt, uint32_t phys, uint32_t flags);  /* 只准映射使用者區；0 / -1 */
void     pd_set(uint32_t pd, uint32_t virt, uint32_t pte);   /* page table 已經有了：那一格直接換成 pte，清 TLB（Step 36）*/
int      pd_table(uint32_t pd, uint32_t virt);              /* 先把 virt 那 4 MB 的 page table 配好（Step 35）；0，沒頁框 -1 */
uint32_t pd_lookup(uint32_t pd, uint32_t virt);             /* 那一頁的 PTE；沒有回 0 */
int      pd_unmap(uint32_t pd, uint32_t virt);               /* Step 24：清掉使用者區的一頁、還掉它的頁框；0，沒映射 -1，那個頁框還有別的行程在用 1 */
uint32_t pd_fork(uint32_t pd);                              /* Step 26：複製使用者區的「映射」，頁框共用；沒頁框回 0 */
void     paging_cpu(uint32_t n, uint32_t *buf);            /* 第 n 顆 CPU 複製頁用的 4 KB（Step 43）*/
#define PAGING_WINDOWS 0xF4000000u   /* 接頁框用的幾頁：第一頁給 swap（Step 36），再來每顆 CPU 一頁。網卡的暫存器在 0xF0000000 起 128 KB（Step 30）*/
void     paging_windows_init(void);                         /* 第一個行程之前呼叫一次 */
uint32_t *paging_window(uint32_t frame);                    /* 把一個頁框接到這一顆自己的窗口，回傳可以寫它的位址。下一次呼叫就換掉；中斷要關著（Step 50）*/
int      cow_break(uint32_t virt);                          /* Step 26：目前 CR3 裡這一頁是 COW 就讓它可寫；0；不是 COW -1；沒頁框 -2；等的時候這一頁變了 1，要重來（Step 43）。複本是 fork 時答應過的（Step 34）*/
uint32_t pd_destroy(uint32_t pd);                           /* 還掉使用者區的頁、page table 與 page directory；回傳還了幾頁 */

#endif /* PAGING_H */
