/* =============================================================================
 * ata.h — ATA（IDE）硬碟驅動，PIO、輪詢（Step 22）
 * =============================================================================
 *  只管主通道（primary）的 master：QEMU 的 -drive file=os.img 預設就接在這裡。
 *  資料由 CPU 經過 I/O port 一個 word 一個 word 搬（PIO），不用 DMA；也不用 IRQ14：
 *  送出命令之後反覆讀狀態暫存器，等硬碟準備好（輪詢）。
 *  LBA 是整顆硬碟的磁區號（LBA28：最多 2^28 個磁區 = 128 GB）。
 * ========================================================================== */
#ifndef ATA_H
#define ATA_H

#include "types.h"

#define ATA_SECTOR_SIZE 512

int      ata_init(void);                                            /* IDENTIFY；有硬碟 0，沒有 -1。印出型號與大小 */
uint32_t ata_sectors(void);                                         /* 整顆硬碟有幾個磁區（IDENTIFY 的 word 60–61）*/
int      ata_read(uint32_t lba, uint32_t count, void *buf);         /* 成功 0；錯誤或超出範圍 -1 */
int      ata_write(uint32_t lba, uint32_t count, const void *buf);  /* 寫完送 cache flush；成功 0，錯誤 -1 */
int      ata_write_fast(uint32_t lba, uint32_t count, const void *buf);   /* 同上，但不 flush（Step 36）：斷電之後就沒有意義的資料，或自己決定什麼時候 flush */
int      ata_flush(void);                                               /* 之前寫的全部真的寫進去了才回來（Step 39）*/

#endif /* ATA_H */
