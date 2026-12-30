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
static uint32_t nread, fail_in, fail_out, fail_times;
static int fail_done;

void disk_set_probe(void (*fn)(void)) {
    probe = fn;
}

void disk_fail_read(uint32_t nth) {
    fail_in = nth;
}

void disk_fail_write(uint32_t nth, uint32_t times, int done) {
    fail_out = nth;
    fail_times = times;
    fail_done = done;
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

/* 這一次要不要說失敗（測試用）*/
static int should_fail(void) {
    if (fail_out == 0 || --fail_out != 0) {
        return 0;
    }
    fail_out = --fail_times ? 1 : 0;
    return 1;
}

int disk_write_fast(uint32_t lba, uint32_t count, const void *buf) {
    if (!in_range(lba, count)) {
        return -1;
    }
    int fail = should_fail();
    int r = fail && !fail_done ? -1 : ata_write_fast(FS_LBA + lba, count, buf);
    return fail ? -1 : r;
}

int disk_flush(void) {
    if (!ready) {
        return -1;
    }
    int fail = should_fail();
    int r = ata_flush();
    return fail ? -1 : r;
}
