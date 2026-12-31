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
uint32_t pmm_alloc_frame(void);        /* 配一個頁框，回傳它的實體位址；沒有空的、或剩下的都答應給行程了（Step 34）回 0 */
#define  PMM_LOW_KEEP 32u              /* Step 24：至少留這麼多個，不給使用者的頁（8 個行程各要 2 個，加上 kernel heap）*/
uint32_t pmm_alloc_user_frame(void);   /* Step 24：同上，但先從 4 MB 以上找、最後留 PMM_LOW_KEEP 個；給只經過虛擬位址用的頁 */
int      pmm_free_frame(uint32_t addr);/* 還回一個頁框；0 = 成功，-1 = 位址不對或本來就是空的 */

/* Step 34：先答應、用到才配。promised 是「答應了、還沒配」的頁數；上面兩個配頁框的函式都不會動到它們的份，
 *  所以答應過的一定配得到。 */
int      pmm_promise(uint32_t n);      /* 答應 n 頁；0，或 -1 = 空的頁框加上空的 swap 格不夠（什麼都沒變）*/
void     pmm_unpromise(uint32_t n);    /* 答應過、沒用到的 n 頁不要了 */
uint32_t pmm_take_user_frame(void);    /* 不用承諾的一個：把搬到硬碟的頁讀回來時用（Step 36）。頁框不夠就先搬走一頁 */
#define  PMM_FLOOR    8u               /* Step 36：kernel 自己拿的時候，至少留這麼多給答應過的頁輪流用 */
uint32_t pmm_alloc_promised(void);     /* 兌現一頁：promised 少一，回傳頁框 */
uint32_t pmm_alloc_promised_now(void); /* 同上，但是不騰位子：手上有 cow_lock、不能去等大鎖的時候用（Step 43）。先看 pmm_low */
int      pmm_low(void);                /* 空的頁框只剩留著的那幾個，而且有 swap：該騰位子了 */
void     pmm_make_room(void);          /* 搬到夠為止。會去等大鎖：手上不能有小鎖，回來之後之前看到的 PTE 要重看 */
void     pmm_put_back(uint32_t frame); /* 剛兌現的一頁映射不進去：頁框還掉，承諾還在 */
uint32_t pmm_promised(void);

/* Step 26：一個頁框可以有好幾個行程在用（fork 之後）。bitmap 只記「有沒有人用」，另外記「多出來幾個人」。
 *  pmm_free_frame 遇到還有別人在用的，只把人數減一，不會真的還掉。 */
void     pmm_share_init(void);         /* 從 heap 拿一張表：每個頁框 1 byte，全部 0（heap_init 之後呼叫一次）*/
int      pmm_share_frame(uint32_t addr);   /* 多一個人用；0 = 成功，-1 = 沒有這張表或人太多 */
int      pmm_frame_shared(uint32_t addr);  /* 除了自己，還有別人在用嗎 */
uint32_t pmm_free_count(void);         /* 目前空著的頁框數 */
uint32_t pmm_total_frames(void);       /* bitmap 管的頁框總數（0 到最高的可用位址）*/

#endif /* PMM_H */
