/* =============================================================================
 * heap.h — kernel heap：kmalloc / kfree（Step 11）
 * =============================================================================
 *  PMM 一次給一整頁（4 KB）。heap 把頁切成任意大小的區塊：
 *      [ 標頭 16 bytes | 使用者的資料（16 的倍數）][ 標頭 | 資料 ] …
 *  所有區塊依位址排成一串（implicit list），標頭記大小、是否空著、前一塊在哪。
 *  heap 放在虛擬位址 HEAP_START 起，不夠時向 PMM 要頁、用 map_page 接在尾端。
 * ========================================================================== */
#ifndef HEAP_H
#define HEAP_H

#include "types.h"

#define HEAP_START   0xE0000000u   /* 需求分頁區（0xD…）之後；page directory 第 896 項 */
#define HEAP_LIMIT   0xE0400000u   /* 最多 4 MB：一張 page table 管得到的範圍 */
#define HEAP_ALIGN   16            /* 回傳的指標都對齊 16 bytes */

void  heap_init(void);             /* 映射第一頁，整頁當成一個空區塊 */
void *kmalloc(uint32_t size);      /* 失敗回 0 */
void  kfree(void *p);              /* 0 什麼都不做；重複釋放、不是區塊開頭的指標：印警告、忽略 */
extern uint32_t kfree_refused;      /* 還了不該還的，印一行、不理它的次數（測試看有沒有多；Step 50）*/

/* 走過全部區塊：區塊數、空區塊數、空著的 bytes、heap 映射了幾頁；
 * 回 0 = 結構完好；-1 = 標頭被改壞（magic、size、前後鏈接不對），停在那裡；-2 = 有兩個空塊相鄰（沒合併）*/
int   heap_walk(uint32_t *blocks, uint32_t *free_blocks, uint32_t *free_bytes, uint32_t *pages);

#endif /* HEAP_H */
