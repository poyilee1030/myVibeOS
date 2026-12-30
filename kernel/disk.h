/* =============================================================================
 * disk.h — block device：檔案系統的那一段磁區（Step 22，取代 Step 16 的 ramdisk.h）
 * =============================================================================
 *  FAT 驅動只認這個介面：以 512 bytes 的磁區為單位讀寫，磁區號從 0 起算到 disk_sectors() - 1。
 *  它的磁區 0 是硬碟的 FS_LBA（layout.h）：這一層負責加上這個位移、擋住超出範圍的存取，
 *  下面換成什麼硬體（Step 16 的 RAM disk、Step 22 的 ATA 硬碟）FAT 都不用改。
 * ========================================================================== */
#ifndef DISK_H
#define DISK_H

#include "types.h"

#define SECTOR_SIZE 512

int      disk_init(void);                                            /* 確認硬碟夠大、印出位置；成功 0 */
uint32_t disk_sectors(void);                                         /* 檔案系統有幾個磁區 */
int      disk_read(uint32_t lba, uint32_t count, void *buf);         /* 成功 0；超出範圍或硬碟出錯 -1 */
int      disk_write_fast(uint32_t lba, uint32_t count, const void *buf);   /* 同上，但是可能還在硬碟的快取裡：之後要 disk_flush（Step 39）*/
int      disk_flush(void);                                           /* 之前寫的全部真的寫進去了才回來 */

uint32_t disk_reads(void);                                           /* 開機以來讀了幾個磁區（Step 35：看一頁一頁讀省了多少）*/

/* 測試用（Step 25）：每次 disk_read 讀完之後呼叫 fn；0 = 不用。拿來把「讀到一半被換走」變成每次都發生 */
void disk_set_probe(void (*fn)(void));
/* 測試用（Step 39）：從第 nth 次寫入或 flush 起連續 times 次說失敗；0 = 不要。
 * done = 1：其實做了（flush 逾時就是這樣）；0：真的沒做 */
void disk_fail_write(uint32_t nth, uint32_t times, int done);
void disk_fail_read(uint32_t nth);         /* 測試用：從現在起第 nth 次 disk_read 說讀不出來；0 = 不要（Step 37）*/

#endif /* DISK_H */
