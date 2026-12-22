/* =============================================================================
 * pmm.h — 實體記憶體管理（Physical Memory Manager，Step 9）的公開介面
 * =============================================================================
 *  以 4 KB 的「頁框」（page frame）為單位，記錄每一塊實體記憶體是空的還是被用了。
 *  資料結構是 bitmap：一個 bit 代表一個頁框，1 = 用掉（或不能用）、0 = 空著。
 * ========================================================================== */
#ifndef PMM_H
#define PMM_H

#include "types.h"

#define PAGE_SIZE 4096u

void     pmm_init(void);               /* 讀 E820 地圖、建 bitmap、保留第一個 1 MB（會印出地圖與統計）*/
uint32_t pmm_alloc_frame(void);        /* 配一個頁框，回傳它的實體位址；沒有空的回 0 */
uint32_t pmm_alloc_user_frame(void);   /* Step 24：同上，但先從 4 MB 以上找；給只經過虛擬位址用的頁（使用者的頁）*/
int      pmm_free_frame(uint32_t addr);/* 還回一個頁框；0 = 成功，-1 = 位址不對或本來就是空的 */
uint32_t pmm_free_count(void);         /* 目前空著的頁框數 */
uint32_t pmm_total_frames(void);       /* bitmap 管的頁框總數（0 到最高的可用位址）*/

#endif /* PMM_H */
