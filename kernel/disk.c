/* =============================================================================
 * disk.c — 檔案系統的分割區（Step 22）
 * =============================================================================
 *  os.img 的佈局（layout.h）：LBA 0 是 Stage 1，接著 KERNEL_SECTORS 個磁區是 kernel，
 *  FS_LBA 起 FS_SECTORS 個磁區是 FAT12。FAT 說「讀磁區 0」，意思是讀 boot sector，
 *  也就是硬碟的 LBA FS_LBA。把「分割區裡的磁區號」和「整顆硬碟的磁區號」搞混，
 *  FAT 會讀到 Stage 1 的程式碼，把它當成 BPB。
 * ========================================================================== */

#include "disk.h"
#include "ata.h"
#include "layout.h"
#include "print.h"
#include "vga.h"

static int ready;
static void (*probe)(void);
static uint32_t nread, fail_in, fail_out;

void disk_set_probe(void (*fn)(void)) {
    probe = fn;
}

void disk_fail_read(uint32_t nth) {
    fail_in = nth;
}

void disk_fail_write(uint32_t nth) {
    fail_out = nth;
}

int disk_init(void) {
    if (ata_sectors() < FS_LBA + FS_SECTORS) {
        vga_write("disk: the disk is too small for the file system\n");
        return -1;
    }
    ready = 1;
    vga_write("disk: file system at LBA ");
    print_dec(FS_LBA);
    vga_write(", ");
    print_dec(FS_SECTORS);
    vga_write(" sectors (");
    print_dec(FS_SECTORS * SECTOR_SIZE / 1024);
    vga_write(" KB)\n");
    return 0;
}

uint32_t disk_sectors(void) {
    return FS_SECTORS;
}

uint32_t disk_reads(void) {
    return nread;
}

static int in_range(uint32_t lba, uint32_t count) {
    return ready && lba < FS_SECTORS && count <= FS_SECTORS - lba;
}

int disk_read(uint32_t lba, uint32_t count, void *buf) {
    if (!in_range(lba, count)) {
        return -1;
    }
    if (fail_in && --fail_in == 0) {
        return -1;
    }
    nread += count;
    int r = ata_read(FS_LBA + lba, count, buf);    /* 分割區的磁區號 + 位移 = 硬碟的磁區號 */
    if (probe) {
        probe();
    }
    return r;
}

int disk_write(uint32_t lba, uint32_t count, const void *buf) {
    if (!in_range(lba, count)) {
        return -1;
    }
    int r = ata_write(FS_LBA + lba, count, buf);
    return fail_out && --fail_out == 0 ? -1 : r;   /* 寫是寫了，卻說失敗：和 flush 逾時一樣 */
}
