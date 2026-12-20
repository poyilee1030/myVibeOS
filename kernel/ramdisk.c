/* =============================================================================
 * ramdisk.c — RAM disk（Step 16）
 * =============================================================================
 *  Stage 1 開機時用 BIOS 的 LBA 讀取，把磁碟映像後面那 RAMDISK_SECTORS 個磁區（FAT12 映像）
 *  整個讀到 RAMDISK_ADDR（見 layout.h）。這塊在第一個 1 MB 裡，PMM 不會配出去，
 *  開分頁之後也在一對一映射的範圍內，所以 kernel 直接用實體位址讀。
 * ========================================================================== */

#include "ramdisk.h"
#include "layout.h"
#include "print.h"
#include "vga.h"

void ramdisk_init(void) {
    vga_write("ramdisk: ");
    print_dec(RAMDISK_SECTORS);
    vga_write(" sectors (");
    print_dec(RAMDISK_SECTORS * SECTOR_SIZE / 1024);
    vga_write(" KB) at ");
    print_hex32(RAMDISK_ADDR);
    vga_putchar('\n');
}

uint32_t ramdisk_sectors(void) {
    return RAMDISK_SECTORS;
}

int ramdisk_read(uint32_t lba, uint32_t count, void *buf) {
    if (lba >= RAMDISK_SECTORS || count > RAMDISK_SECTORS - lba) {
        return -1;                     /* 這樣寫不會溢位：lba + count 可能繞回 0 */
    }
    const uint8_t *src = (const uint8_t *)RAMDISK_ADDR + lba * SECTOR_SIZE;
    uint8_t *dst = buf;
    for (uint32_t i = 0; i < count * SECTOR_SIZE; i++) {
        dst[i] = src[i];
    }
    return 0;
}
