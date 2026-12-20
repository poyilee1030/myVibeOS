/* =============================================================================
 * ramdisk.h — RAM disk：放在記憶體裡的磁碟（Step 16）
 * =============================================================================
 *  block device 的介面只有一件事：以 512 bytes 的磁區為單位讀。上面的 FAT 驅動只認這個介面，
 *  不知道磁區其實就在 RAMDISK_ADDR 的記憶體裡；以後換成真的 IDE 磁碟，只要換掉這一層。
 * ========================================================================== */
#ifndef RAMDISK_H
#define RAMDISK_H

#include "types.h"

#define SECTOR_SIZE 512

void     ramdisk_init(void);                                   /* 印出位置與大小 */
uint32_t ramdisk_sectors(void);                                /* 一共幾個磁區 */
int      ramdisk_read(uint32_t lba, uint32_t count, void *buf); /* 成功 0；超出範圍 -1，什麼都不讀 */

#endif /* RAMDISK_H */
