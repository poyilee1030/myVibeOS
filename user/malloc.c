/* =============================================================================
 * malloc.c — 使用者程式的 malloc / free（Step 24）
 * =============================================================================
 *  兩層：sbrk 一次向 kernel 要整頁（一次 system call、kernel 只管頁），malloc 在 ring 3 把頁切成小塊。
 *  大部分的 malloc 不進 kernel。做法和 Step 11 的 kmalloc 一樣：
 *    每塊 = 16 bytes 標頭 + 資料；first-fit、太大就切、釋放時和前後的空塊合併。
 *  kernel 完全不知道這些區塊的存在：標頭寫壞了，壞的只有這個程式自己。
 *
 *  和 kmalloc 不同的地方：break 不是只有 malloc 會動，程式自己也可以呼叫 sbrk，所以兩次要來的空間
 *  中間可能夾著一段不是我們的。那一段一個 byte 都不能碰（連標頭也不能寫在那裡），
 *  所以下一塊不能只用「自己 + 16 + size」算：標頭多記一個 next，合併之前先確認兩塊真的相鄰。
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
    struct block *next;                 /* 位址上的後一塊；最後一塊是 0。標頭剛好 16 bytes，資料區才會對齊 16 */
};

static struct block *first, *last;      /* 還沒 malloc 過都是 0 */
static struct mutex lock;               /* 整個 heap 一把（Step 51）。fork 的時候別條正拿著的話，子行程裡它永遠不會放：好幾條執行緒的程式，fork 之後只能馬上 exec 或 exit */

/* b 的資料區結束在哪裡：下一塊緊接在這裡才算相鄰 */
static unsigned end_of(struct block *b) {
    return (unsigned)(b + 1) + b->size;
}

/* grow：向 kernel 要空間，讓最後一塊是夠放 need bytes 的空塊；要不到回 0 */
static struct block *grow(unsigned need) {
    unsigned brk = (unsigned)sbrk(0);
    int extend = last && last->magic == FREE && end_of(last) == brk;   /* 尾端的空塊緊貼著 break：接著用 */
    unsigned have = extend ? last->size + HDR : 0;
    unsigned skip = -brk & 15;                                       /* 程式自己 sbrk 過奇怪的大小：補到 16 的倍數 */
    unsigned bytes = (need + HDR - have + PAGE - 1) & ~(PAGE - 1);   /* 整頁整頁要 */
    if (sbrk((int)(skip + bytes)) < 0) {
        return 0;
    }
    if (extend) {
        last->size += bytes;
        return last;
    }
    struct block *b = (struct block *)(brk + skip);
    b->magic = FREE;
    b->size = bytes - HDR;
    b->prev = last;
    b->next = 0;
    if (last) last->next = b;
    else      first = b;
    last = b;
    return b;
}

static void split(struct block *b, unsigned need) {
    if (b->size < need + HDR + 16) {
        return;                                                      /* 剩下的放不下一塊：整塊給出去 */
    }
    struct block *rest = (struct block *)((char *)(b + 1) + need);
    rest->magic = FREE;
    rest->size = b->size - need - HDR;
    rest->prev = b;
    rest->next = b->next;
    b->size = need;
    b->next = rest;
    if (rest->next) rest->next->prev = rest;
    else            last = rest;
}

static void *take(unsigned size) {
    if (size == 0 || size > MAX_SIZE) {
        return 0;
    }
    unsigned need = (size + 15) & ~15u;
    struct block *b = first;
    while (b && !(b->magic == FREE && b->size >= need)) {            /* first-fit */
        b = b->next;
    }
    if (!b && !(b = grow(need))) {
        return 0;
    }
    split(b, need);
    b->magic = USED;
    return b + 1;
}

/* b 和它後面那塊都空著、而且真的相鄰：併成一塊 */
static void merge_next(struct block *b) {
    struct block *n = b->next;
    if (!n || b->magic != FREE || n->magic != FREE || end_of(b) != (unsigned)n) {
        return;
    }
    b->size += HDR + n->size;
    b->next = n->next;
    if (b->next) b->next->prev = b;
    else         last = b;
}

static void give(void *p) {
    /* 先走一遍確認 p 真的是某一塊的資料區，才去看它前面的標頭：不是 malloc 給的位址，前面可能連讀都不能讀 */
    struct block *b = first;
    while (b && (void *)(b + 1) != p) {
        b = b->next;
    }
    if (!b || b->magic != USED) {
        puts("free: not a block in use, ignored\n");                 /* 還兩次，或不是 malloc 給的 */
        return;
    }
    b->magic = FREE;
    merge_next(b);
    if (b->prev) {
        merge_next(b->prev);
    }
}

void *malloc(unsigned size) {
    mutex_lock(&lock);
    void *p = take(size);
    mutex_unlock(&lock);
    return p;
}

void free(void *p) {
    if (!p) {
        return;
    }
    mutex_lock(&lock);
    give(p);
    mutex_unlock(&lock);
}
