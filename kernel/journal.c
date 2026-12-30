/* =============================================================================
 * journal.c — write-ahead log（Step 39）
 * =============================================================================
 *
 * 【問題】建一個目錄要寫 4 個磁區，硬碟一次只保證一個。斷在中間就是半套。
 *
 * 【做法】先把這一批要改的磁區「完整的內容」寫到日誌裡，連同一個標記；然後才去改真正的位置。
 *    ① 標記與內容：一個命令寫 n + 1 個連續的磁區 → flush      ← 這裡之前斷電：當作沒發生過
 *    ② 真正的位置：n 個磁區 → flush                          ← 這裡斷電：開機時從日誌重做一遍
 *    ③ 標記清成 0（不用 flush）
 *  重做就是把同樣的內容再寫一次。寫幾次結果都一樣，所以重做到一半又斷電也沒關係。
 *
 * 【標記】magic、檢查和、幾個、每一個要寫到哪裡。檢查和連內容一起算：硬碟可能先寫了標記、內容還沒寫完就斷電，
 *  那時檢查和不合，就當作沒有這一批。所以 ① 的標記與內容可以一起送，中間不用多一次 flush。
 *
 * 【兩個 flush 不能省】硬碟有自己的快取，寫的順序不一定照我們送的：
 *    省掉 ① 的：真正的位置可能先寫進去，日誌還沒有。斷電就是半套，而且沒有東西可以重做。
 *    省掉 ② 的：標記可能先清掉，真正的位置還沒寫。
 *  ③ 不用：標記沒清掉的話，最多是開機時把同樣的內容再寫一次。下一批的 ① 會蓋掉它，那時 flush 一起把 ③ 也送進去。
 *
 * 【放在哪裡】FAT 開頭的保留區（BPB 的「保留幾個磁區」）。照規格讀的工具會跳過它，不知道有日誌也讀得懂。
 * ========================================================================== */

#include "journal.h"
#include "disk.h"
#include "print.h"
#include "vga.h"

#define MAGIC 0x474F4C56u              /* "VLOG" */

struct mark {                          /* 日誌的第一個磁區 */
    uint32_t magic;                    /* 0 = 沒有 */
    uint32_t sum;                      /* 從 n 起到最後一個磁區的內容 */
    uint32_t n;
    uint32_t lba[JOURNAL_MAX];
    uint8_t  zero[SECTOR_SIZE - 12 - 4 * JOURNAL_MAX];
};

static struct {                        /* 和硬碟上的日誌一模一樣，所以 ① 一個命令就寫完 */
    struct mark mark;
    uint8_t data[JOURNAL_MAX][SECTOR_SIZE];
} batch;

static uint32_t log_start;             /* 標記在哪個磁區 */
static int unfinished;                 /* ① 做完了、② 失敗：這一批算數，要先把它做完才能有下一批 */
static int broken;                     /* 不知道硬碟上的標記是什麼樣子：不能再寫了 */

static uint32_t checksum(void) {       /* FNV-1a */
    const uint8_t *p = (const uint8_t *)&batch.mark.n, *end = batch.data[batch.mark.n];
    uint32_t h = 0x811C9DC5u;
    while (p < end) h = (h ^ *p++) * 0x01000193u;
    return h;
}

/* 標記清成 0。硬碟上的，不是記憶體裡的 */
static int clear_mark(void) {
    static const uint8_t none[SECTOR_SIZE];
    return disk_write_fast(log_start, 1, none);
}

/* ② 與 ③：日誌裡的每一個磁區寫到真正的位置，都寫進去了才清標記 */
static int checkpoint(void) {
    for (uint32_t i = 0; i < batch.mark.n; i++) {
        if (disk_write_fast(batch.mark.lba[i], 1, batch.data[i]) != 0) return -1;
    }
    if (disk_flush() != 0) return -1;
    clear_mark();                      /* 失敗也沒關係：重做一次的結果一樣 */
    batch.mark.n = 0;
    return 0;
}

/* 硬碟上的日誌讀進 batch。有完整的一批 1，沒有 0，讀不出來 -1 */
static int load(uint32_t total) {
    if (disk_read(log_start, 1, &batch.mark) != 0) return -1;
    uint32_t n = batch.mark.n;
    int good = batch.mark.magic == MAGIC && n > 0 && n <= JOURNAL_MAX;
    if (good && disk_read(log_start + 1, n, batch.data) != 0) return -1;
    good = good && checksum() == batch.mark.sum;
    for (uint32_t i = 0; good && i < n; i++) {
        good = batch.mark.lba[i] > log_start + JOURNAL_MAX && batch.mark.lba[i] < total;   /* 不准寫到 boot sector 與日誌自己 */
    }
    if (!good) batch.mark.n = 0;
    return good;
}

int journal_mount(uint32_t start, uint32_t sectors, uint32_t total) {
    if (sectors < JOURNAL_MAX + 1) return -1;
    log_start = start;
    unfinished = broken = 0;
    int found = load(total);
    if (found < 0) return -1;
    uint32_t n = batch.mark.n;
    if (found && checkpoint() != 0) return -1;
    vga_write("journal: ");
    if (found) {
        vga_write("redid ");
        print_dec(n);
        vga_write(n == 1 ? " sector\n" : " sectors\n");
    } else {
        vga_write("nothing to redo\n");
    }
    return 0;
}

int journal_begin(void) {
    if (unfinished && checkpoint() == 0) unfinished = 0;
    return broken || unfinished ? -1 : 0;
}

int journal_write(uint32_t lba, const void *buf) {
    uint32_t i = 0;
    while (i < batch.mark.n && batch.mark.lba[i] != lba) i++;
    if (i == JOURNAL_MAX) return -1;
    if (i == batch.mark.n) batch.mark.lba[batch.mark.n++] = lba;
    for (uint32_t k = 0; k < SECTOR_SIZE; k++) batch.data[i][k] = ((const uint8_t *)buf)[k];
    return 0;
}

int journal_read(uint32_t lba, void *buf) {
    for (uint32_t i = 0; i < batch.mark.n; i++) {
        if (batch.mark.lba[i] != lba) continue;
        for (uint32_t k = 0; k < SECTOR_SIZE; k++) ((uint8_t *)buf)[k] = batch.data[i][k];
        return 0;
    }
    return disk_read(lba, 1, buf);
}

void journal_abort(void) {
    batch.mark.n = 0;
}

int journal_commit(void) {
    uint32_t n = batch.mark.n;
    if (n == 0) return 0;
    for (uint32_t i = n; i < JOURNAL_MAX; i++) batch.mark.lba[i] = 0;
    batch.mark.magic = MAGIC;
    batch.mark.sum = checksum();
    if (disk_write_fast(log_start, n + 1, &batch) != 0 || disk_flush() != 0) {
        /* 說失敗，但是說不定寫進去了，下次開機就會重做一個「失敗」的動作。把標記清掉；連這個都做不到，就不要再寫了 */
        broken = clear_mark() != 0 || disk_flush() != 0;
        journal_abort();
        return -1;
    }
    unfinished = checkpoint() != 0;    /* 從 ① 做完起就算數。② 失敗也是成功：內容還在 batch 裡，讀得到，下次再寫 */
    return 0;
}

int journal_pending(void) {
    struct mark now;
    return disk_read(log_start, 1, &now) != 0 ? -1 : now.magic == MAGIC ? (int)now.n : 0;
}
