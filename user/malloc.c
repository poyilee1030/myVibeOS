/* =============================================================================
 * malloc.c — 使用者程式的 malloc / free（Step 24）
 * =============================================================================
 *  兩層：sbrk 一次向 kernel 要整頁（一次 system call、kernel 只管頁），malloc 在 ring 3 把頁切成小塊。
 *  大部分的 malloc 不進 kernel。做法和 Step 11 的 kmalloc 一樣：
 *    每塊 = 16 bytes 標頭 + 資料；first-fit、太大就切、釋放時和前後的空塊合併。
 *  kernel 完全不知道這些區塊的存在：標頭寫壞了，壞的只有這個程式自己。
 *
 *  和 kmalloc 不同的地方：break 不是只有 malloc 會動，程式自己也可以呼叫 sbrk。
 *  要來的頁和上一塊不相連時，中間那一段不是我們的，用一個「永遠用掉」的區塊蓋住它，串列就不會斷。
 * ========================================================================== */
#include "ulib.h"

#define USED     0xA110CA7Eu
#define FREE     0xF2EEB10Cu
#define HDR      16u
#define PAGE     4096u
#define MAX_SIZE 0x400000u              /* 使用者區只有 4 MB：更大的不用問 kernel，也免得下面的加法溢位 */

struct block {
    unsigned magic;                     /* USED 或 FREE */
    unsigned size;                      /* 資料區幾 bytes（16 的倍數，不含標頭）*/
    struct block *prev;                 /* 位址上的前一塊；第一塊是 0 */
    unsigned pad;                       /* 標頭湊成 16 bytes：資料區才會對齊 16 */
};

static struct block *first, *last;      /* 還沒 malloc 過都是 0 */

static struct block *next(struct block *b) {
    return b == last ? 0 : (struct block *)((char *)(b + 1) + b->size);
}

static struct block *append(unsigned at, unsigned size, unsigned magic) {
    struct block *b = (struct block *)at;
    b->magic = magic;
    b->size = size;
    b->prev = last;
    if (!first) first = b;
    last = b;
    return b;
}

/* grow：向 kernel 要空間，讓最後一塊是夠放 need bytes 的空塊；要不到回 0 */
static struct block *grow(unsigned need) {
    unsigned brk = (unsigned)sbrk(0);
    unsigned end = last ? (unsigned)(last + 1) + last->size : 0;     /* 上一次要來的空間到哪裡為止 */
    unsigned joined = last && end == brk;
    unsigned have = joined && last->magic == FREE ? last->size + HDR : 0;   /* 尾端的空塊可以接著用 */
    unsigned skip = -brk & 15;                                       /* 程式自己 sbrk 過奇怪的大小：補到 16 的倍數 */
    unsigned bytes = (need + HDR - have + PAGE - 1) & ~(PAGE - 1);   /* 整頁整頁要 */
    if (sbrk((int)(skip + bytes)) < 0) {
        return 0;
    }
    if (have) {
        last->size += bytes;
        return last;
    }
    if (last && !joined) {
        append(end, brk + skip - end - HDR, USED);                   /* 中間不是我們的：蓋住，永遠不釋放 */
    }
    return append(brk + skip, bytes - HDR, FREE);
}

static void split(struct block *b, unsigned need) {
    if (b->size < need + HDR + 16) {
        return;                                                      /* 剩下的放不下一塊：整塊給出去 */
    }
    struct block *after = next(b);
    struct block *rest = (struct block *)((char *)(b + 1) + need);
    rest->magic = FREE;
    rest->size = b->size - need - HDR;
    rest->prev = b;
    b->size = need;
    if (after) after->prev = rest;
    else       last = rest;
}

void *malloc(unsigned size) {
    if (size == 0 || size > MAX_SIZE) {
        return 0;
    }
    unsigned need = (size + 15) & ~15u;
    struct block *b = first;
    while (b && !(b->magic == FREE && b->size >= need)) {            /* first-fit */
        b = next(b);
    }
    if (!b && !(b = grow(need))) {
        return 0;
    }
    split(b, need);
    b->magic = USED;
    return b + 1;
}

/* b 和它後面那塊（空的）併成一塊 */
static void merge_next(struct block *b) {
    struct block *n = next(b), *after = next(n);
    b->size += HDR + n->size;
    n->magic = 0;                                                    /* 舊標頭作廢：再 free 它會被認出來 */
    if (after) after->prev = b;
    else       last = b;
}

void free(void *p) {
    if (!p) {
        return;
    }
    struct block *b = (struct block *)p - 1;
    if (b->magic != USED) {
        puts("free: not a block in use, ignored\n");                 /* 還兩次，或不是 malloc 給的 */
        return;
    }
    b->magic = FREE;
    struct block *n = next(b);
    if (n && n->magic == FREE) merge_next(b);
    if (b->prev && b->prev->magic == FREE) merge_next(b->prev);
}
