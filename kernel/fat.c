/* =============================================================================
 * fat.c — FAT12 驅動（Step 16 唯讀；Step 23 起可以寫）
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
#include "disk.h"
#include "print.h"
#include "vga.h"

#define FAT_MAX_SECTORS 12             /* FAT12 最多 4084 個 cluster × 1.5 bytes ≈ 6 KB = 12 個磁區 */

static uint8_t  fat_buf[FAT_MAX_SECTORS * SECTOR_SIZE];   /* 第一份 FAT 整份讀進來 */
static uint8_t  sec_buf[SECTOR_SIZE];                     /* 讀目錄、讀檔案用的一個磁區 */
static uint32_t sec_cached = 0xFFFFFFFFu;                 /* sec_buf 現在裝的是哪個磁區 */
static int      mounted;
struct mutex    fat_lock;

static uint32_t spc;                   /* sectors per cluster */
static uint32_t root_start, root_entries, data_start, nclusters;
static uint32_t fat_start, fat_count, fat_sectors;   /* Step 23：寫 FAT 時要知道每一份在哪、有幾份 */
static uint32_t fat_dirty;             /* 記憶體裡的 FAT 哪幾個磁區改過、還沒寫回去（第 i 個 bit = 第 i 個磁區；Step 37）*/

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)rd16(p) | ((uint32_t)rd16(p + 2) << 16); }

static const uint8_t *read_sector(uint32_t lba) {
    if (lba != sec_cached) {
        if (disk_read(lba, 1, sec_buf) != 0) {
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
    if (total > disk_sectors()) return bad("file system larger than the disk");

    root_start  = reserved + nfats * fatsz;
    data_start  = root_start + (root_entries * 32 + SECTOR_SIZE - 1) / SECTOR_SIZE;
    if (data_start >= total) return bad("no data area");
    nclusters   = (total - data_start) / spc;
    if (nclusters >= 4085) return bad("not FAT12 (too many clusters)");
    if ((nclusters + 1) * 3 / 2 + 2 > fatsz * SECTOR_SIZE) return bad("FAT too small");  /* 最後一項 n = nclusters + 1 要讀 2 bytes */

    if (disk_read(reserved, fatsz, fat_buf) != 0) return bad("cannot read the FAT");
    fat_start = reserved;
    fat_count = nfats;
    fat_sectors = fatsz;
    fat_dirty = 0;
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
        if (!s) return -1;
        const uint8_t *e = s + (i % (SECTOR_SIZE / 32)) * 32;
        if (e[0] == 0x00) return 0;                    /* 0x00：這一項和之後都是空的 */
        if (e[0] == 0xE5) continue;                    /* 0xE5：刪除了 */
        if (e[11] == 0x0F) continue;                   /* 長檔名的片段（VFAT），這裡不支援 */
        if (e[11] & 0x18) continue;                    /* 0x08 卷標、0x10 子目錄：都不是檔案 */
        if (seen++ == index) {
            entry_to_file(e, f);
            f->entry = (uint16_t)i;
            return 1;
        }
    }
    return 0;
}

static char upper(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c; }

int fat_open(const char *name, struct fat_file *f) {
    int r;
    for (uint32_t i = 0; (r = fat_dir(i, f)) > 0; i++) {
        int k = 0;
        while (name[k] && upper(name[k]) == f->name[k]) k++;
        if (name[k] == 0 && f->name[k] == 0) return 0;
    }
    return r < 0 ? -2 : -1;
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

/* =============================================================================
 * Step 23：寫入
 * =============================================================================
 *  三種東西要寫：資料區的 cluster、FAT（每一份都要寫）、根目錄的目錄項。順序決定了「寫到一半斷電」的後果：
 *    寫檔：資料 → FAT → 目錄項。斷在中間，最壞是 FAT 裡多了幾個沒人用的 cluster（漏掉空間），
 *          不會出現「目錄項指向還沒寫好的 cluster」。
 *          Step 37 起 FAT 有兩個磁區：斷在它們中間，鏈的尾巴可能接到一個 FAT 說「沒人用」的 cluster。
 *          兩個磁區沒辦法一起寫，這要等日誌（Step 39）。
 *    刪檔：目錄項 → FAT。斷在中間，最壞也是漏掉幾個 cluster，不會有檔案指向已經還回去的 cluster。
 *  每一步都是 disk_write，ATA 寫完會 flush（Step 22）。
 * ========================================================================== */

static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v) { wr16(p, (uint16_t)v); wr16(p + 2, (uint16_t)(v >> 16)); }

/* FAT12 的第 n 項設成 v：和讀一樣從 byte n × 1.5 起的 16 位元字，但只改屬於自己的 12 位，
 * 另外 4 位是隔壁那一項的，要原樣留著 */
static void fat_set(uint16_t n, uint16_t v) {
    uint32_t off = n + n / 2;
    uint16_t w = rd16(fat_buf + off);
    if (n & 1) {
        w = (uint16_t)((w & 0x000F) | (v << 4));
    } else {
        w = (uint16_t)((w & 0xF000) | (v & 0x0FFF));
    }
    wr16(fat_buf + off, w);
    fat_dirty |= 1u << (off / SECTOR_SIZE) | 1u << ((off + 1) / SECTOR_SIZE);   /* 一項可能跨在兩個磁區上 */
}

/* 記憶體裡的 FAT 寫回硬碟：每一份都寫（只寫第一份，別的系統讀第二份就會看到舊的）。
 *  Step 37 起 FAT 不只一個磁區：只寫改過的。寫失敗就留著記號，下次再寫 */
static int fat_flush(void) {
    for (uint32_t k = 0; k < fat_count; k++) {
        for (uint32_t i = 0; i < fat_sectors; i++) {
            if ((fat_dirty >> i & 1) && disk_write(fat_start + k * fat_sectors + i, 1, fat_buf + i * SECTOR_SIZE) != 0) {
                return -1;
            }
        }
    }
    fat_dirty = 0;
    return 0;
}

/* 找一個空的 cluster（FAT 裡值是 0），標成「最後一個」。沒有了回 0 */
static uint16_t alloc_cluster(void) {
    for (uint16_t c = 2; c < nclusters + 2; c++) {
        if (fat_next(c) == 0) {
            fat_set(c, 0xFFF);
            return c;
        }
    }
    return 0;
}

/* 從 c 起整條鏈還成 0 */
static void free_chain(uint16_t c) {
    for (uint32_t steps = 0; cluster_ok(c) && steps <= nclusters; steps++) {
        uint16_t next = fat_next(c);
        fat_set(c, 0);
        c = next;
    }
}

uint32_t fat_free_clusters(void) {
    uint32_t n = 0;
    for (uint16_t c = 2; mounted && c < nclusters + 2; c++) {
        n += fat_next(c) == 0;
    }
    return n;
}

/* 改一個磁區裡的幾個 byte：讀進 sec_buf、改、寫回（sec_buf 仍是這個磁區的內容，快取不會變舊）*/
static uint8_t *sector_for_update(uint32_t lba) {
    return (uint8_t *)read_sector(lba);
}

static int sector_write_back(uint32_t lba) {
    if (disk_write(lba, 1, sec_buf) != 0) {
        sec_cached = 0xFFFFFFFFu;          /* 寫失敗：硬碟上是什麼不確定了，快取作廢 */
        return -1;
    }
    return 0;
}

/* 根目錄第 i 項 → struct fat_file（不管它是不是第幾個「檔案」）。是一般檔案 1，不是 0 */
static int fat_dir_entry(uint32_t i, struct fat_file *f) {
    if (i >= root_entries) return 0;
    const uint8_t *s = read_sector(root_start + i / (SECTOR_SIZE / 32));
    if (!s) return 0;
    const uint8_t *e = s + (i % (SECTOR_SIZE / 32)) * 32;
    if (e[0] == 0x00 || e[0] == 0xE5 || (e[11] & 0x18)) return 0;
    entry_to_file(e, f);
    f->entry = (uint16_t)i;
    return 1;
}

int fat_refresh(struct fat_file *f) {
    return fat_dir_entry(f->entry, f) ? 0 : -1;
}

uint32_t fat_cluster_bytes(void) {
    return spc * SECTOR_SIZE;
}

/* 硬碟上每一份 FAT 都讀出來，和記憶體裡的比：全部一樣 1 */
int fat_copies_agree(void) {
    static uint8_t buf[SECTOR_SIZE];
    for (uint32_t k = 0; k < fat_count; k++) {
        for (uint32_t j = 0; j < fat_sectors; j++) {
            if (disk_read(fat_start + k * fat_sectors + j, 1, buf) != 0) return 0;
            for (uint32_t i = 0; i < SECTOR_SIZE; i++) {
                if (buf[i] != fat_buf[j * SECTOR_SIZE + i]) return 0;
            }
        }
    }
    return 1;
}

/* 目錄項的大小與第一個 cluster 寫回去 */
static int update_entry(const struct fat_file *f) {
    uint32_t lba = root_start + f->entry / (SECTOR_SIZE / 32);
    uint8_t *s = sector_for_update(lba);
    if (!s) return -1;
    uint8_t *e = s + (f->entry % (SECTOR_SIZE / 32)) * 32;
    wr16(e + 26, f->cluster);
    wr32(e + 28, f->size);
    return sector_write_back(lba);
}

/* "hello.txt" → "HELLO   TXT"（11 bytes）。只收 8.3、英文字母、數字、_、-；不合就 -1 */
static int to_83(const char *name, uint8_t out[11]) {
    for (int i = 0; i < 11; i++) out[i] = ' ';
    int k = 0, i = 0;
    for (; name[k] && name[k] != '.'; k++, i++) {
        if (i == 8) return -1;
        out[i] = (uint8_t)upper(name[k]);
    }
    if (i == 0) return -1;
    if (name[k] == '.') {
        k++;
        for (i = 8; name[k]; k++, i++) {
            if (i == 11) return -1;
            out[i] = (uint8_t)upper(name[k]);
        }
        if (i == 8) return -1;                         /* "abc." 點後面沒有東西 */
    }
    for (i = 0; i < 11; i++) {
        uint8_t c = out[i];
        int pad_ok = c == ' ' && (i == 7 || i == 10 || out[i + 1] == ' ');   /* 空白只能是名字或副檔名後面的填充 */
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || pad_ok)) return -1;
    }
    return 0;
}

/* 根目錄裡找 11 個 byte 完全一樣的名字，不管屬性（fat_dir 會跳過卷標與子目錄，這裡不能跳）。
 * 找到回它的位置，沒有回 -1，讀不出來回 -2 */
static int find_raw(const uint8_t raw[11], uint8_t *attr) {
    for (uint32_t i = 0; i < root_entries; i++) {
        const uint8_t *s = read_sector(root_start + i / (SECTOR_SIZE / 32));
        if (!s) return -2;
        const uint8_t *e = s + (i % (SECTOR_SIZE / 32)) * 32;
        if (e[0] == 0x00) return -1;
        if (e[0] == 0xE5) continue;
        int k = 0;
        while (k < 11 && (e[k] == raw[k] || (k == 0 && e[0] == 0x05 && raw[0] == 0xE5))) k++;
        if (k == 11) {
            *attr = e[11];
            return (int)i;
        }
    }
    return -1;
}

int fat_create(const char *name, struct fat_file *f) {
    if (!mounted) return -1;
    uint8_t raw[11], attr;
    if (to_83(name, raw) != 0) return -2;
    int at = find_raw(raw, &attr);
    if (at == -2) return -1;                           /* 不知道有沒有同名的：不能再建一個 */
    if (at >= 0) {
        if (attr & 0x19) return -2;                    /* 唯讀、卷標、子目錄：不能當成檔案清空，也不能再建一個同名的 */
        if (!fat_dir_entry((uint32_t)at, f)) return -1;
        uint16_t first = f->cluster;                   /* 已經有了：清成 0 bytes（像 creat）*/
        f->cluster = 0;
        f->size = 0;
        if (update_entry(f) != 0) return -1;           /* 先讓目錄項不再指向那些 cluster…… */
        free_chain(first);                             /* ……再把它們還回去 */
        return fat_flush();
    }
    for (uint32_t i = 0; i < root_entries; i++) {     /* 找空的目錄項：0x00（沒用過）或 0xE5（刪掉的）*/
        uint32_t lba = root_start + i / (SECTOR_SIZE / 32);
        uint8_t *s = sector_for_update(lba);
        if (!s) return -1;
        uint8_t *e = s + (i % (SECTOR_SIZE / 32)) * 32;
        if (e[0] != 0x00 && e[0] != 0xE5) continue;
        for (int k = 0; k < 32; k++) e[k] = 0;
        for (int k = 0; k < 11; k++) e[k] = raw[k];
        if (e[0] == 0xE5) e[0] = 0x05;                 /* 真的以 0xE5 開頭的名字存成 0x05 */
        e[11] = 0x20;                                  /* archive：一般檔案 */
        if (sector_write_back(lba) != 0) return -1;
        entry_to_file(e, f);
        f->entry = (uint16_t)i;
        return 0;
    }
    return -3;
}

int fat_write(struct fat_file *f, uint32_t off, const void *buf, uint32_t len) {
    if (!mounted || off > f->size) return -1;         /* 不能在檔尾之後留洞 */
    if (len == 0) return 0;
    uint32_t csize = spc * SECTOR_SIZE;
    if (f->cluster == 0) {                             /* 空檔案：配第一個 cluster */
        uint16_t c = alloc_cluster();
        if (!c) return -1;
        f->cluster = c;
    }
    /* 走到 off 所在的 cluster；off 剛好在一個 cluster 的尾巴（例如檔案正好 512 bytes）就要再接一個 */
    uint16_t c = f->cluster;
    for (uint32_t skip = off / csize; skip; skip--) {
        uint16_t next = fat_next(c);
        if (next >= FAT_EOC) {
            next = alloc_cluster();
            if (!next) return -1;
            fat_set(c, next);                          /* 舊的最後一個接到新的 */
        }
        if (!cluster_ok(next)) return -1;
        c = next;
    }
    const uint8_t *src = buf;
    uint32_t pos = off % csize, done = 0;
    while (done < len) {
        uint32_t lba = data_start + (uint32_t)(c - 2) * spc + pos / SECTOR_SIZE;
        uint32_t in = pos % SECTOR_SIZE, n = SECTOR_SIZE - in;
        if (n > len - done) n = len - done;
        uint8_t *s = sector_for_update(lba);           /* 只寫半個磁區也要整個寫回：先讀出原本的內容 */
        if (!s) break;
        for (uint32_t i = 0; i < n; i++) s[in + i] = src[done + i];
        if (sector_write_back(lba) != 0) break;
        done += n;
        pos += n;
        if (pos == csize && done < len) {              /* 這個 cluster 寫滿了，還有：下一個（沒有就配）*/
            uint16_t next = fat_next(c);
            if (next >= FAT_EOC) {
                next = alloc_cluster();
                if (!next) break;
                fat_set(c, next);
            }
            if (!cluster_ok(next)) break;
            c = next;
            pos = 0;
        }
    }
    /* ① 資料寫完了 → ② FAT → ③ 目錄項的大小 */
    if (fat_flush() != 0) return -1;                   /* 目錄項還沒改，這幾個 byte 等於沒寫：不能說寫了 */
    if (off + done > f->size) f->size = off + done;
    if (update_entry(f) != 0) return -1;
    return done ? (int)done : -1;
}

int fat_unlink(const char *name) {
    struct fat_file f;
    int r = mounted ? fat_open(name, &f) : -1;
    if (r != 0) return r;
    uint32_t lba = root_start + f.entry / (SECTOR_SIZE / 32);
    uint8_t *s = sector_for_update(lba);
    if (!s) return -2;
    s[(f.entry % (SECTOR_SIZE / 32)) * 32] = 0xE5;     /* ① 目錄項標成刪除 */
    if (sector_write_back(lba) != 0) return -2;
    free_chain(f.cluster);                             /* ② cluster 還回去 */
    return fat_flush() == 0 ? 0 : -2;
}
