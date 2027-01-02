/* =============================================================================
 * fat.c — FAT12 驅動（Step 16 唯讀；Step 23 起可以寫；Step 38 子目錄與路徑）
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
 *
 * 【目錄】（Step 38）子目錄也是檔案：一條 cluster 鏈，內容是一格一格 32 bytes 的目錄項。
 *  根目錄是特例：在固定的地方、大小固定、不在資料區，所以沒有 cluster 號碼。這裡用 0 代表它
 *  （cluster 從 2 起算，0 不會是別人；硬碟上「..」指到根目錄時，規格要求寫的也是 0）。
 *  「哪一個目錄的第幾項」兩個數字合起來才認得出一個檔案。
 *
 * 【錯誤】回傳負的 errno（syscall_nr.h）。「沒有」與「讀不出來」要分清楚：讀不出來就當成沒有，會去建一個同名的。
 * ========================================================================== */

#include "fat.h"
#include "syscall_nr.h"
#include "disk.h"
#include "journal.h"
#include "print.h"
#include "vga.h"

#define PER_SECTOR (SECTOR_SIZE / 32)  /* 一個磁區幾個目錄項 */
#define ATTR_VOLUME 0x08               /* 卷標：在根目錄裡佔一項，不是檔案 */
#define ATTR_LFN    0x0F               /* 長檔名的片段（VFAT），這裡不支援 */
#define FAT_MAX_SECTORS 12             /* FAT12 最多 4084 個 cluster × 1.5 bytes ≈ 6 KB = 12 個磁區 */

static uint8_t  fat_buf[FAT_MAX_SECTORS * SECTOR_SIZE];   /* 第一份 FAT 整份讀進來 */
static uint8_t  sec_buf[SECTOR_SIZE];                     /* 讀目錄、讀檔案用的一個磁區 */
static uint32_t sec_cached = 0xFFFFFFFFu;                 /* sec_buf 現在裝的是哪個磁區 */
static int      mounted;
struct mutex    fat_lock;

static uint32_t spc;                   /* sectors per cluster */
static uint32_t root_start, root_entries, data_start, nclusters;
static uint32_t fat_start, fat_count, fat_sectors;   /* Step 23：寫 FAT 時要知道每一份在哪、有幾份 */
static uint32_t fat_dirty;             /* 這一批改過記憶體裡的 FAT 哪幾個磁區（第 i 個 bit = 第 i 個磁區；Step 37）*/
static uint8_t  fat_kept[FAT_MAX_SECTORS * SECTOR_SIZE];  /* 上一批做完時的 FAT：這一批不要了，就從這裡拿回來（Step 39）*/

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)rd16(p) | ((uint32_t)rd16(p + 2) << 16); }

static const uint8_t *read_sector(uint32_t lba) {
    if (lba != sec_cached) {
        if (journal_read(lba, sec_buf) != 0) {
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

    if (reserved < JOURNAL_MAX + 2) return bad("no room for the journal");
    /* 最大的一批：每一份 FAT 的每一個磁區，加上 mkdir 的新目錄與上一層新接的 cluster（寫檔是兩個磁區與目錄項）*/
    if (nfats * fatsz + (spc > 1 ? 2 * spc : 3) > JOURNAL_MAX) return bad("too big for the journal");
    if (journal_mount(1, reserved - 1, total) != 0) return bad("cannot read or redo the journal");   /* Step 39：先重做，再讀任何東西 */
    if (disk_read(reserved, fatsz, fat_buf) != 0) return bad("cannot read the FAT");
    for (uint32_t i = 0; i < fatsz * SECTOR_SIZE; i++) fat_kept[i] = fat_buf[i];
    sec_cached = 0xFFFFFFFFu;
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
    f->attr    = e[11];
    f->cluster = rd16(e + 26);
    f->size    = rd32(e + 28);
}

/* 目錄 dir 的第 i 項在哪個磁區：根目錄直接算，子目錄照 FAT 走（FAT 在記憶體裡，走一遍不用讀硬碟）。
 * 有 1、超過目錄的尾巴 0、鏈壞了 -EIO */
static int dir_sector(uint16_t dir, uint32_t i, uint32_t *lba) {
    uint32_t s = i / PER_SECTOR;
    if (dir == 0) {
        *lba = root_start + s;
        return i < root_entries;
    }
    uint16_t c = dir;
    if (s / spc > nclusters) return -EIO;              /* 比整個磁碟還長：鏈繞成一圈 */
    for (uint32_t skip = s / spc; ; skip--) {
        if (!cluster_ok(c)) return -EIO;
        if (skip == 0) break;
        c = fat_next(c);
        if (c >= FAT_EOC) return 0;
    }
    *lba = data_start + (uint32_t)(c - 2) * spc + s % spc;
    return 1;
}

/* 走訪目錄都用這一個：從第 *i 項起（含）找下一個有東西的，*i 停在那裡，*e 指到它（在 sec_buf 裡，下一次讀硬碟就不見了）。
 * 有 1、沒有了 0、讀不出來 -EIO。跳過刪除的與長檔名的片段；卷標不跳，要不要由呼叫的人決定 */
static int next_entry(uint16_t dir, uint32_t *i, const uint8_t **e) {
    for (;; (*i)++) {
        uint32_t lba;
        int r = dir_sector(dir, *i, &lba);
        if (r <= 0) return r;
        const uint8_t *s = read_sector(lba);
        if (!s) return -EIO;
        *e = s + (*i % PER_SECTOR) * 32;
        if ((*e)[0] == 0x00) return 0;                 /* 0x00：這一項和之後都是空的 */
        if ((*e)[0] != 0xE5 && (*e)[11] != ATTR_LFN) return 1;   /* 0xE5：刪除了 */
    }
}

int fat_dir(uint16_t dir, uint32_t index, struct fat_file *f) {
    if (!mounted) return 0;
    const uint8_t *e;
    int r;
    for (uint32_t i = 0, seen = 0; (r = next_entry(dir, &i, &e)) > 0; i++) {
        if (e[11] & ATTR_VOLUME) continue;
        if (seen++ == index) {
            entry_to_file(e, f);
            f->dir = dir;
            f->entry = (uint16_t)i;
            return 1;
        }
    }
    return r;
}

static char upper(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c; }

static int same_name(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

/* 根目錄自己：沒有目錄項指到它，做一個假的 */
static void the_root(struct fat_file *f) {
    f->name[0] = '/';
    f->name[1] = 0;
    f->attr = FAT_ATTR_DIR;
    f->size = 0;
    f->dir = f->cluster = 0;
    f->entry = 0xFFFF;
}

/* 目錄 dir 裡叫 name（大寫）的那一項。有 0、沒有 -ENOENT、讀不出來 -EIO。volume = 1 是找卷標：它不是檔案，可以和檔案同名。
 * 「.」與「..」在硬碟上真的有這兩項，不用特別處理；只有根目錄沒有：都是它自己 */
static int lookup(uint16_t dir, const char *name, struct fat_file *f, int volume) {
    if (dir == 0 && !volume && (same_name(name, ".") || same_name(name, ".."))) {
        the_root(f);
        return 0;
    }
    const uint8_t *e;
    int r;
    for (uint32_t i = 0; (r = next_entry(dir, &i, &e)) > 0; i++) {
        entry_to_file(e, f);
        f->dir = dir;
        f->entry = (uint16_t)i;
        if (!same_name(name, f->name) || !(f->attr & ATTR_VOLUME) != !volume) continue;
        if ((f->attr & FAT_ATTR_DIR) && f->cluster == 0) {
            if (!same_name(name, "..")) return -EIO;   /* 只有「..」可以寫 0（上一層是根目錄）*/
            the_root(f);
        }
        return 0;
    }
    return r < 0 ? r : -ENOENT;
}

/* 走路徑（Step 38）：一段一段走到最後一段「之前」。*dir = 最後一段在哪個目錄裡，last = 最後一段（大寫）。
 *  建檔的時候最後一段還不存在，所以在這裡停。「/」自己沒有最後一段：當成「.」。
 *  *slash = 後面還有「/」，那就一定要是目錄 */
static int walk(uint16_t cwd, const char *path, uint16_t *dir, char last[NAME_MAX + 1], int *slash) {
    if (!mounted) return -EIO;
    if (!*path) return -ENOENT;
    *dir = *path == '/' ? 0 : cwd;
    last[0] = '.';
    last[1] = 0;
    *slash = 0;
    while (*path == '/') path++;
    while (*path) {
        int n = 0;
        for (; path[n] && path[n] != '/'; n++) {
            if (n == NAME_MAX) return -ENAMETOOLONG;
            last[n] = upper(path[n]);
        }
        last[n] = 0;
        path += n;
        *slash = *path == '/';
        while (*path == '/') path++;
        if (*path) {                                   /* 後面還有：這一段要是目錄，走進去 */
            struct fat_file d;
            int r = lookup(*dir, last, &d, 0);
            if (r != 0) return r;
            if (!(d.attr & FAT_ATTR_DIR)) return -ENOTDIR;
            *dir = d.cluster;
        }
    }
    return 0;
}

int fat_open(uint16_t cwd, const char *path, struct fat_file *f) {
    uint16_t dir;
    char last[NAME_MAX + 1];
    int slash, r = walk(cwd, path, &dir, last, &slash);
    if (r == 0) r = lookup(dir, last, f, 0);
    if (r != 0) return r;
    return slash && !(f->attr & FAT_ATTR_DIR) ? -ENOTDIR : 0;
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
 *  三種東西要寫：資料區的 cluster、FAT（每一份都要寫）、目錄項。以前靠順序：先寫裡面的，最後才讓別人看得到，
 *  斷在中間最壞是漏掉幾個 cluster。FAT 有兩個磁區之後（Step 37），連這個都不一定了。
 *  Step 39 起每一個動作包成一批，交給 journal.c：不是全有就是全無，順序不重要了。
 *      begin → 改（只在記憶體）→ end：成功就 commit；失敗就全部不算，記憶體裡的也還原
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

/* 記憶體裡的 FAT 改過的磁區放進這一批：每一份都寫（只寫第一份，別的系統讀第二份就會看到舊的）*/
static int fat_flush(void) {
    for (uint32_t k = 0; k < fat_count; k++) {
        for (uint32_t i = 0; i < fat_sectors; i++) {
            if ((fat_dirty >> i & 1) && journal_write(fat_start + k * fat_sectors + i, fat_buf + i * SECTOR_SIZE) != 0) {
                return -1;
            }
        }
    }
    return 0;
}

/* 一批的開始與結束（Step 39）。begin 回 0 之後一定要呼叫 end */
static int begin(void) {
    if (!mounted || journal_begin() != 0) return -EIO;
    fat_dirty = 0;
    return 0;
}

/* r < 0：這個動作失敗了，全部不算。不然 commit。回傳 r，或 commit 失敗的 -EIO */
static int end(int r) {
    if (r >= 0 && (fat_flush() != 0 || journal_commit() != 0)) r = -EIO;
    if (r < 0) journal_abort();
    uint8_t *from = r < 0 ? fat_kept : fat_buf, *to = r < 0 ? fat_buf : fat_kept;
    for (uint32_t i = 0; i < fat_sectors * SECTOR_SIZE; i++) {
        if (fat_dirty >> (i / SECTOR_SIZE) & 1) to[i] = from[i];
    }
    if (r < 0) sec_cached = 0xFFFFFFFFu;               /* 裡面可能是不算的內容 */
    return r;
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

/* 改一個磁區裡的幾個 byte：讀進 sec_buf、改、放進這一批（sec_buf 仍是這個磁區的內容，快取不會變舊）*/
static uint8_t *sector_for_update(uint32_t lba) {
    return (uint8_t *)read_sector(lba);
}

static int sector_write_back(uint32_t lba) {
    return journal_write(lba, sec_buf);
}

/* 目錄 dir 的第 i 項讀進 sec_buf，回傳它的位址，*lba 是哪個磁區。沒有這一項或讀不出來回 0 */
static uint8_t *entry_at(uint16_t dir, uint32_t i, uint32_t *lba) {
    if (dir_sector(dir, i, lba) <= 0) return 0;
    uint8_t *s = sector_for_update(*lba);
    return s ? s + (i % PER_SECTOR) * 32 : 0;
}

int fat_refresh(struct fat_file *f) {
    uint32_t lba;
    const uint8_t *e = entry_at(f->dir, f->entry, &lba);
    if (!e || e[0] == 0x00 || e[0] == 0xE5 || (e[11] & (ATTR_VOLUME | FAT_ATTR_DIR))) return -1;
    entry_to_file(e, f);
    return 0;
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
    uint32_t lba;
    uint8_t *e = entry_at(f->dir, f->entry, &lba);
    if (!e) return -1;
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

/* 一個空的目錄 cluster（Step 38）：整個清成 0，不然以前的檔案留下的內容會被當成目錄項。
 * dots = 1：這是新目錄的第一個 cluster，開頭兩項是「.」（自己）與「..」（上一層，根目錄寫 0）*/
static int clear_dir_cluster(uint16_t c, int dots, uint16_t parent) {
    for (uint32_t k = spc; k-- > 0; ) {
        uint32_t lba = data_start + (uint32_t)(c - 2) * spc + k;
        for (uint32_t i = 0; i < SECTOR_SIZE; i++) sec_buf[i] = 0;
        sec_cached = lba;
        if (k == 0 && dots) {
            for (int i = 0; i < 2; i++) {
                uint8_t *e = sec_buf + i * 32;
                for (int j = 0; j < 11; j++) e[j] = j <= i ? '.' : ' ';
                e[11] = FAT_ATTR_DIR;
                wr16(e + 26, i == 0 ? c : parent);     /* 大小留 0：目錄規定寫 0，多長要看鏈 */
            }
        }
        if (sector_write_back(lba) != 0) return -EIO;
    }
    return 0;
}

/* 目錄 dir 裡還沒有 name：可以建一個嗎？可以就把 11 個 byte 的名字放進 raw。和卷標同名的不建：別的工具會認錯 */
static int new_name(uint16_t dir, const char *name, uint8_t raw[11]) {
    struct fat_file label;
    if (to_83(name, raw) != 0) return -EINVAL;
    int r = lookup(dir, name, &label, 1);
    return r == 0 ? -EINVAL : r == -ENOENT ? 0 : r;
}

/* 目錄 dir 裡加一項：找一格空的（0x00 沒用過、0xE5 刪掉的）；裝滿了就再接一個 cluster，根目錄不能變長 */
static int add_entry(uint16_t dir, const uint8_t raw[11], uint8_t attr, uint16_t cluster, struct fat_file *f) {
    for (uint32_t i = 0; ; i++) {
        uint32_t lba;
        int r = dir_sector(dir, i, &lba);
        if (r < 0) return r;
        if (r == 0) {
            uint16_t last = dir, c;
            if (dir == 0 || !(c = alloc_cluster())) return -ENOSPC;
            while (fat_next(last) < FAT_EOC) last = fat_next(last);
            if (clear_dir_cluster(c, 0, 0) != 0) return -EIO;
            fat_set(last, c);
            if (dir_sector(dir, i, &lba) <= 0) return -EIO;
        }
        uint8_t *s = sector_for_update(lba);
        if (!s) return -EIO;
        uint8_t *e = s + (i % PER_SECTOR) * 32;
        if (e[0] != 0x00 && e[0] != 0xE5) continue;
        for (int k = 0; k < 32; k++) e[k] = k < 11 ? raw[k] : 0;
        if (e[0] == 0xE5) e[0] = 0x05;                 /* 真的以 0xE5 開頭的名字存成 0x05 */
        e[11] = attr;
        wr16(e + 26, cluster);
        if (sector_write_back(lba) != 0) return -EIO;
        entry_to_file(e, f);
        f->dir = dir;
        f->entry = (uint16_t)i;
        return 0;
    }
}

static int create(uint16_t cwd, const char *path, struct fat_file *f) {
    uint16_t dir;
    char last[NAME_MAX + 1];
    uint8_t raw[11];
    int slash, r = walk(cwd, path, &dir, last, &slash);
    if (r != 0) return r;
    r = lookup(dir, last, f, 0);
    if (r == 0) {
        if (f->attr & FAT_ATTR_DIR) return -EISDIR;
        if (f->attr & 0x01) return -EINVAL;            /* 唯讀：不能清空 */
        if (slash) return -ENOTDIR;
        uint16_t first = f->cluster;                   /* 已經有了：清成 0 bytes（像 creat）*/
        f->cluster = 0;
        f->size = 0;
        free_chain(first);
        return update_entry(f) == 0 ? 0 : -EIO;
    }
    if (r != -ENOENT) return r;                        /* 不知道有沒有同名的：不能再建一個 */
    if (slash) return -EISDIR;
    r = new_name(dir, last, raw);
    return r != 0 ? r : add_entry(dir, raw, 0x20, 0, f);   /* 0x20 archive：一般檔案 */
}

int fat_create(uint16_t cwd, const char *path, struct fat_file *f) {
    int r = begin();
    return r != 0 ? r : end(create(cwd, path, f));
}

static int make_dir(uint16_t cwd, const char *path) {
    uint16_t dir;
    char last[NAME_MAX + 1];
    uint8_t raw[11];
    struct fat_file f;
    int slash, r = walk(cwd, path, &dir, last, &slash);
    if (r != 0) return r;                              /* 中間那幾段沒有，和最後一段沒有是兩回事 */
    r = lookup(dir, last, &f, 0);
    if (r == 0) return -EEXIST;
    if (r != -ENOENT) return r;
    r = new_name(dir, last, raw);
    if (r != 0) return r;
    uint16_t c = alloc_cluster();
    if (!c) return -ENOSPC;
    if (clear_dir_cluster(c, 1, dir) != 0) return -EIO;
    return add_entry(dir, raw, FAT_ATTR_DIR, c, &f);   /* 上一層放不下：剛配的 cluster 跟著這一批一起不算 */
}

int fat_mkdir(uint16_t cwd, const char *path) {
    int r = begin();
    return r != 0 ? r : end(make_dir(cwd, path));
}

/* 寫最多一個磁區那麼長（可能跨在兩個磁區上）：這是一批。寫了幾個；一個都沒寫成 -1 */
static int write_some(struct fat_file *f, uint32_t off, const void *buf, uint32_t len) {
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
        if (!s) return -1;                             /* 整段不算。只留前半段的話，後半段的 cluster 已經接上去了 */
        for (uint32_t i = 0; i < n; i++) s[in + i] = src[done + i];
        if (sector_write_back(lba) != 0) return -1;
        done += n;
        pos += n;
        if (pos == csize && done < len) {              /* 這個 cluster 寫滿了，還有：下一個（沒有就配）*/
            uint16_t next = fat_next(c);
            if (next >= FAT_EOC) {
                next = alloc_cluster();
                if (!next) break;                      /* 滿了：已經寫的算數 */
                fat_set(c, next);
            }
            if (!cluster_ok(next)) return -1;
            c = next;
            pos = 0;
        }
    }
    if (off + done > f->size) f->size = off + done;
    return update_entry(f) == 0 ? (int)done : -1;
}

/* 一批放不下太多磁區，所以一段一段寫，每一段自己是一批：斷電時前面幾段在、後面的不在，不會有寫到一半的一段 */
int fat_write(struct fat_file *f, uint32_t off, const void *buf, uint32_t len) {
    if (!mounted || off > f->size) return -1;         /* 不能在檔尾之後留洞 */
    uint32_t done = 0;
    while (done < len) {
        uint32_t n = len - done < SECTOR_SIZE ? len - done : SECTOR_SIZE;
        struct fat_file before = *f;
        int put = begin();
        if (put == 0) put = end(write_some(f, off + done, (const uint8_t *)buf + done, n));
        if (put < 0) {
            *f = before;
            return done ? (int)done : -1;
        }
        done += (uint32_t)put;
        if (put < (int)n) break;                       /* 硬碟滿了 */
    }
    return (int)done;
}

/* 目錄項標成刪除 → cluster 還回去。檔案與空的目錄都一樣 */
static int remove(const struct fat_file *f) {
    uint32_t lba;
    uint8_t *e = entry_at(f->dir, f->entry, &lba);
    if (!e) return -EIO;
    e[0] = 0xE5;
    free_chain(f->cluster);
    return sector_write_back(lba) == 0 ? 0 : -EIO;
}

int fat_unlink(uint16_t cwd, const char *path) {
    struct fat_file f;
    int r = fat_open(cwd, path, &f);
    if (r != 0) return r;
    if (f.attr & FAT_ATTR_DIR) return -EISDIR;
    r = begin();
    return r != 0 ? r : end(remove(&f));
}

/* 換名字（Step 57）。to 還沒有：只改那 11 個 byte。to 已經是檔案：它那一格改成指到 from 的內容，它原本的 cluster 還回去，
 * from 那一格標成刪除。兩格在不同的磁區也沒關係：都在同一批裡，斷電只有換了與沒換兩種 */
static int change_name(uint16_t cwd, const char *from, const char *to) {
    uint16_t dir, other;
    char last[NAME_MAX + 1];
    uint8_t raw[11];
    struct fat_file f, old;
    uint32_t lba;
    uint8_t *e;
    int slash, r = fat_open(cwd, from, &f);
    if (r != 0) return r;
    if (f.name[0] == '.' || f.name[0] == '/') return -EINVAL;      /* 路徑的最後是 . 或 ..，或根目錄：沒有自己的那一格 */
    if ((r = walk(cwd, from, &dir, last, &slash)) != 0 || (r = walk(cwd, to, &other, last, &slash)) != 0) return r;
    if (dir != other) return -EXDEV;
    if (slash && !(f.attr & FAT_ATTR_DIR)) return -ENOTDIR;
    r = lookup(dir, last, &old, 0);
    if (r == 0 && old.entry == f.entry) return 0;                  /* 換成自己（大小寫不算）*/
    if (r == 0) {
        if (old.attr & FAT_ATTR_DIR) return -EISDIR;
        if (f.attr & FAT_ATTR_DIR)   return -ENOTDIR;
        if (old.attr & 0x01)         return -EINVAL;               /* 唯讀 */
        free_chain(old.cluster);
        old.cluster = f.cluster;
        old.size = f.size;
        if (update_entry(&old) != 0 || !(e = entry_at(dir, f.entry, &lba))) return -EIO;
        e[0] = 0xE5;
    } else {
        if (r != -ENOENT) return r;
        if ((r = new_name(dir, last, raw)) != 0) return r;
        if (!(e = entry_at(dir, f.entry, &lba))) return -EIO;
        for (int i = 0; i < 11; i++) e[i] = raw[i];
    }
    return sector_write_back(lba) == 0 ? 0 : -EIO;
}

int fat_rename(uint16_t cwd, const char *from, const char *to) {
    int r = begin();
    return r != 0 ? r : end(change_name(cwd, from, to));
}

int fat_rmdir(uint16_t cwd, const char *path) {
    struct fat_file f;
    const uint8_t *e;
    int r = fat_open(cwd, path, &f);
    if (r != 0) return r;
    if (!(f.attr & FAT_ATTR_DIR)) return -ENOTDIR;
    if (f.name[0] == '.' || f.cluster == 0) return -EINVAL;   /* 路徑的最後是 . 或 ..：這一項不能單獨刪；根目錄也不行 */
    for (uint32_t i = 0; (r = next_entry(f.cluster, &i, &e)) > 0; i++) {
        if (e[0] != '.') return -ENOTEMPTY;            /* . 與 .. 不算（別的檔案不能用「.」開頭）*/
    }
    if (r == 0) r = begin();
    return r != 0 ? r : end(remove(&f));
}

/* 目錄 dir 叫什麼（Step 38）：從它往上走，每一層到「..」裡找「第一個 cluster 是我」的那一項，名字從尾巴往前寫。
 * 回傳幾個字；放不下 -ERANGE */
int fat_path(uint16_t dir, char *out, uint32_t max) {
    if (max < 2) return -ERANGE;
    uint32_t at = max;
    out[--at] = 0;
    if (dir == 0) out[--at] = '/';
    while (dir) {
        struct fat_file up, f;
        const uint8_t *e;
        int r = lookup(dir, "..", &up, 0);
        if (r != 0) return -EIO;
        for (uint32_t i = 0; (r = next_entry(up.cluster, &i, &e)) > 0; i++) {
            if ((e[11] & FAT_ATTR_DIR) && rd16(e + 26) == dir) break;
        }
        if (r <= 0) return -EIO;                       /* 上一層說沒有這個目錄：壞了 */
        entry_to_file(e, &f);
        uint32_t n = 0;
        while (f.name[n]) n++;
        if (at < n + 1) return -ERANGE;
        while (n) out[--at] = f.name[--n];
        out[--at] = '/';
        dir = up.cluster;
    }
    for (uint32_t i = 0; at + i < max; i++) out[i] = out[at + i];   /* 搬到開頭 */
    return (int)(max - at - 1);
}
