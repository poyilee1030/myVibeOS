/* =============================================================================
 * fat.c — 唯讀的 FAT12 驅動（Step 16）
 * =============================================================================
 *
 * 【磁碟上的四塊】（數字全部來自 boot sector 的 BPB，不寫死）
 *    reserved（boot sector）→ FAT × nfats → 根目錄 → 資料區
 *  資料區以 cluster 為單位，cluster 從 2 起算：cluster n 的第一個磁區 = data_start + (n − 2) × spc。
 *
 * 【找一個檔案的內容】
 *  根目錄的目錄項（32 bytes）給第一個 cluster 和大小；FAT 的第 n 項是 cluster n 的下一個，
 *  ≥ 0xFF8 表示最後一個。最後一個 cluster 只用到「大小」說的那麼多。
 *
 * 【FAT12 的項目】一項 12 bits，兩項擠在 3 bytes：第 n 項從 byte n × 3 / 2 起讀一個 16-bit 字，
 *  n 是偶數取低 12 位、奇數取高 12 位。
 * ========================================================================== */

#include "fat.h"
#include "ramdisk.h"
#include "print.h"
#include "vga.h"

#define FAT_MAX_SECTORS 12             /* FAT12 最多 4084 個 cluster × 1.5 bytes ≈ 6 KB = 12 個磁區 */

static uint8_t  fat_buf[FAT_MAX_SECTORS * SECTOR_SIZE];   /* 第一份 FAT 整份讀進來 */
static uint8_t  sec_buf[SECTOR_SIZE];                     /* 讀目錄、讀檔案用的一個磁區 */
static uint32_t sec_cached = 0xFFFFFFFFu;                 /* sec_buf 現在裝的是哪個磁區 */
static int      mounted;

static uint32_t spc;                   /* sectors per cluster */
static uint32_t root_start, root_entries, data_start, nclusters;

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)rd16(p) | ((uint32_t)rd16(p + 2) << 16); }

static const uint8_t *read_sector(uint32_t lba) {
    if (lba != sec_cached) {
        if (ramdisk_read(lba, 1, sec_buf) != 0) {
            sec_cached = 0xFFFFFFFFu;
            return 0;
        }
        sec_cached = lba;
    }
    return sec_buf;
}

static int bad(const char *why) {
    vga_write("fat: ");
    vga_write(why);
    vga_putchar('\n');
    return -1;
}

int fat_mount(void) {
    mounted = 0;
    const uint8_t *b = read_sector(0);
    if (!b) return bad("cannot read the boot sector");
    if (b[510] != 0x55 || b[511] != 0xAA) return bad("no boot sector signature");

    uint32_t bps      = rd16(b + 11);
    spc               = b[13];
    uint32_t reserved = rd16(b + 14);
    uint32_t nfats    = b[16];
    root_entries      = rd16(b + 17);
    uint32_t total    = rd16(b + 19) ? rd16(b + 19) : rd32(b + 32);
    uint32_t fatsz    = rd16(b + 22);

    if (bps != SECTOR_SIZE) return bad("only 512-byte sectors");
    if (spc == 0 || (spc & (spc - 1))) return bad("bad sectors per cluster");
    if (nfats == 0 || fatsz == 0 || root_entries == 0 || reserved == 0) return bad("bad BPB");
    if (fatsz > FAT_MAX_SECTORS) return bad("FAT too big for FAT12");
    if (total > ramdisk_sectors()) return bad("file system larger than the disk");

    root_start  = reserved + nfats * fatsz;
    data_start  = root_start + (root_entries * 32 + SECTOR_SIZE - 1) / SECTOR_SIZE;
    if (data_start >= total) return bad("no data area");
    nclusters   = (total - data_start) / spc;
    if (nclusters >= 4085) return bad("not FAT12 (too many clusters)");
    if ((nclusters + 1) * 3 / 2 + 2 > fatsz * SECTOR_SIZE) return bad("FAT too small");  /* 最後一項 n = nclusters + 1 要讀 2 bytes */

    if (ramdisk_read(reserved, fatsz, fat_buf) != 0) return bad("cannot read the FAT");
    mounted = 1;

    vga_write("fat: FAT12, ");
    print_dec(bps);
    vga_write(" bytes/sector, ");
    print_dec(spc);
    vga_write(spc == 1 ? " sector/cluster, " : " sectors/cluster, ");
    print_dec(nfats);
    vga_write(" FATs of ");
    print_dec(fatsz);
    vga_write(fatsz == 1 ? " sector, " : " sectors, ");
    print_dec(root_entries);
    vga_write(" root entries, data from sector ");
    print_dec(data_start);
    vga_write(", ");
    print_dec(nclusters);
    vga_write(" clusters\n");
    return 0;
}

uint16_t fat_next(uint16_t n) {
    uint32_t off = n + n / 2;                          /* n × 1.5 */
    uint16_t w = rd16(fat_buf + off);
    return (n & 1) ? (uint16_t)(w >> 4) : (uint16_t)(w & 0x0FFF);
}

static int cluster_ok(uint16_t c) {
    return c >= 2 && c < nclusters + 2;
}

/* 目錄項 → struct fat_file。名稱是 8 + 3 個字、用空白填滿：去掉空白，有副檔名才加 '.' */
static void entry_to_file(const uint8_t *e, struct fat_file *f) {
    int k = 0;
    for (int i = 0; i < 8 && e[i] != ' '; i++) f->name[k++] = (char)e[i];
    if (f->name[0] == 0x05) f->name[0] = (char)0xE5;   /* 真的以 0xE5 開頭的名字存成 0x05（0xE5 已經代表刪除）*/
    if (e[8] != ' ') {
        f->name[k++] = '.';
        for (int i = 8; i < 11 && e[i] != ' '; i++) f->name[k++] = (char)e[i];
    }
    f->name[k] = 0;
    f->cluster = rd16(e + 26);
    f->size    = rd32(e + 28);
}

int fat_dir(uint32_t index, struct fat_file *f) {
    if (!mounted) return 0;
    uint32_t seen = 0;
    for (uint32_t i = 0; i < root_entries; i++) {
        const uint8_t *s = read_sector(root_start + i / (SECTOR_SIZE / 32));
        if (!s) return 0;
        const uint8_t *e = s + (i % (SECTOR_SIZE / 32)) * 32;
        if (e[0] == 0x00) return 0;                    /* 0x00：這一項和之後都是空的 */
        if (e[0] == 0xE5) continue;                    /* 0xE5：刪除了 */
        if (e[11] == 0x0F) continue;                   /* 長檔名的片段（VFAT），這裡不支援 */
        if (e[11] & 0x18) continue;                    /* 0x08 卷標、0x10 子目錄：都不是檔案 */
        if (seen++ == index) {
            entry_to_file(e, f);
            return 1;
        }
    }
    return 0;
}

static char upper(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c; }

int fat_open(const char *name, struct fat_file *f) {
    for (uint32_t i = 0; fat_dir(i, f); i++) {
        int k = 0;
        while (name[k] && upper(name[k]) == f->name[k]) k++;
        if (name[k] == 0 && f->name[k] == 0) return 0;
    }
    return -1;
}

int fat_read(const struct fat_file *f, uint32_t off, void *buf, uint32_t len) {
    if (!mounted) return -1;
    if (off >= f->size) return 0;
    if (len > f->size - off) len = f->size - off;      /* 最後一個 cluster 只用到檔案大小為止 */

    uint32_t csize = spc * SECTOR_SIZE;
    if ((f->size + csize - 1) / csize > nclusters) return -1;   /* 目錄項說的大小比整個磁碟還大：壞了 */
    uint16_t c = f->cluster;
    for (uint32_t skip = off / csize; skip; skip--) {  /* 照 FAT 走到 off 所在的 cluster */
        if (!cluster_ok(c)) return -1;
        c = fat_next(c);
    }
    uint32_t pos = off % csize, done = 0, steps = 0;
    uint8_t *dst = buf;
    while (done < len) {
        if (!cluster_ok(c)) return -1;                 /* 鏈斷了：大小說還有，FAT 卻說沒了 */
        const uint8_t *s = read_sector(data_start + (uint32_t)(c - 2) * spc + pos / SECTOR_SIZE);
        if (!s) return -1;
        uint32_t in = pos % SECTOR_SIZE, n = SECTOR_SIZE - in;
        if (n > len - done) n = len - done;
        for (uint32_t i = 0; i < n; i++) dst[done + i] = s[in + i];
        done += n;
        pos  += n;
        if (pos == csize) {                            /* 這個 cluster 讀完了：下一個 */
            if (++steps > nclusters) return -1;        /* 走過的 cluster 比磁碟上的還多：鏈繞成一圈 */
            c = fat_next(c);
            pos = 0;
        }
    }
    return (int)done;
}
