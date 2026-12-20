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

#define IDENTITY_LIMIT  0x400000u    /* 一對一映射到這裡為止（4 MB = 一張 page table）*/
#define DEMAND_START    0xD0000000u  /* 需求分頁區：這個範圍裡第一次碰到的頁，#PF handler 當場配一頁 */
#define DEMAND_END      0xE0000000u

void     paging_init(void);                                 /* 建 page directory、一對一映射前 4 MB、開 CR0.PG */
int      map_page(uint32_t virt, uint32_t phys, uint32_t flags);  /* 0 = 成功；-1 = 沒有頁框給 page table */
void     unmap_page(uint32_t virt);                         /* 清掉 PTE 並 invlpg */
uint32_t virt_to_phys(uint32_t virt);                       /* 查兩層表；沒映射回 0xFFFFFFFF */

int  user_range_ok(uint32_t addr, uint32_t len);   /* [addr, addr+len) 每一頁都存在且有 PG_USER（Step 15）*/

#endif /* PAGING_H */
