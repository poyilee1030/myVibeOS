/* =============================================================================
 * journal.h — write-ahead log：好幾個磁區一起寫，不是全有就是全無（Step 39）
 * =============================================================================
 *  fat.c 的每一個動作包成一批：
 *      journal_begin → 要改的磁區一個一個 journal_write（只放在記憶體）→ journal_commit
 *  commit 之前斷電，等於沒做；commit 回來之後斷電，開機時 journal_mount 會重做。
 *  磁區號都是檔案系統裡的（0 = boot sector），和 disk.h 一樣。呼叫的人要拿著 fat_lock。
 * ========================================================================== */
#ifndef JOURNAL_H
#define JOURNAL_H

#include "types.h"

#define JOURNAL_MAX 15                 /* 一批最多改幾個磁區 */

int  journal_mount(uint32_t start, uint32_t sectors, uint32_t total);   /* 日誌在 start 起的 sectors 個磁區。有做完一半的就重做。0 或 -1 */
int  journal_begin(void);              /* 0；硬碟出過錯、還不能寫 -1 */
int  journal_write(uint32_t lba, const void *buf);   /* 這一批要把 lba 寫成 buf。同一個磁區寫兩次，以後面的為準。放不下 -1 */
int  journal_commit(void);             /* 真的寫進硬碟。0；-1 = 一個都沒寫（等於 abort）*/
void journal_abort(void);              /* 這一批不要了 */
int  journal_read(uint32_t lba, void *buf);          /* 讀一個磁區；這一批改過的，讀到改過的 */
int  journal_pending(void);            /* 測試用：硬碟上的日誌裡有幾個磁區等著重做 */

#endif /* JOURNAL_H */
