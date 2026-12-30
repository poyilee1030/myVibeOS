/* =============================================================================
 * swap.h — 頁框不夠時，把一頁搬到硬碟上（Step 36）
 * =============================================================================
 *  搬走之後 PTE 的 P = 0，其他 31 個位元 CPU 不看，拿來記「在硬碟的第幾格」：
 *      [ 第幾格（bit 31–12）| … | PG_SWAPPED（bit 11）| … | P = 0 ]
 *  下面拿 pte 的函式，參數都是這種 PTE。
 * ========================================================================== */
#ifndef SWAP_H
#define SWAP_H

#include "types.h"

struct vm;

void     swap_init(void);                        /* 開始用 swap 區；硬碟太小就不用（一直是 0 格）*/
uint32_t swap_total(void);                       /* 一共幾格（一格一頁）*/
uint32_t swap_free_slots(void);
int      swap_make_room(void);                   /* 挑一頁搬走，多一個空的頁框。0；沒有可以搬的、或寫硬碟失敗 -1（什麼都沒變）*/
int      swap_load(uint32_t pte, uint32_t frame);/* 把那一格讀進 frame；0，讀不出來 -1。格子還佔著，讀好了自己 swap_drop */
void     swap_share(uint32_t pte);               /* fork：多一個人指著這一格 */
int      swap_shared(uint32_t pte);              /* 除了自己，還有別人指著嗎 */
void     swap_drop(uint32_t pte);                /* 少一個人；最後一個走了，格子就空出來 */
void     swap_add(struct vm *vm);                /* 這個位址空間的頁可以挑了 */
void     swap_remove(struct vm *vm);             /* 要拆了：不要再挑它的 */

struct swap_stats {
    uint32_t out, in;                            /* 開機以來寫出去、讀回來幾頁 */
    uint32_t dropped;                            /* 直接丟掉的 text：不用寫，要用再從檔案讀 */
};
extern struct swap_stats swap_stats;

#endif /* SWAP_H */
