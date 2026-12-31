/* =============================================================================
 * acpi.c — RSDP → RSDT → MADT（Step 40）
 * =============================================================================
 *  RSDP  16 bytes 對齊，在 EBDA 的前 1 KB，或 0xE0000–0xFFFFF。以 "RSD PTR " 開頭；它指到 RSDT。
 *  RSDT  一個標頭，後面是其他每一張表的實體位址（各 4 bytes）。
 *  MADT  標頭，local APIC 的位址，再來是一項一項長度不同的紀錄：每一項開頭是種類與長度，種類 0 就是一顆 CPU。
 *  每一張表的 byte 全部加起來，低 8 位元要是 0。不是的話就當作沒有這張表。
 *
 *  【要先映射才能讀】RSDP 在第一個 1 MB，一對一映射得到；RSDT 與 MADT 在記憶體的最高處（128 MB 時約 0x07FE0000），
 *  不在一對一映射的 4 MB 裡。所以留一小段虛擬位址當窗口：要看哪一張，就把窗口對到那幾頁。
 *
 *  【為什麼不用 MP table】比較舊、也比較簡單，可是 SeaBIOS 每個插槽只列一顆：QEMU 的 -smp 2 是一個插槽兩個核心，
 *  看那張表會以為只有一顆。
 * ========================================================================== */

#include "acpi.h"
#include "paging.h"
#include "pmm.h"
#include "print.h"
#include "vga.h"

#define WINDOW        0xFEF00000u     /* 和 local APIC（0xFEE00000）同一格 PDE：只多用一張 page table */
#define WINDOW_PAGES  4u              /* 夠放 16 KB 減去頁內位移：這兩張表都不到 1 KB */

struct rsdp {
    char     sig[8];
    uint8_t  sum;
    char     oem[6];
    uint8_t  revision;
    uint32_t rsdt;
} __attribute__((packed));

struct sdt {                          /* 每一張表都從這 36 bytes 開始 */
    char     sig[4];
    uint32_t length;                  /* 整張表，含這個標頭 */
    uint8_t  revision, sum;
    char     oem[6], oem_table[8];
    uint32_t oem_rev, creator, creator_rev;
} __attribute__((packed));

struct madt_cpu {                     /* 種類 0：一顆 CPU 的 local APIC */
    uint8_t  type, length;
    uint8_t  acpi_id, apic_id;
    uint32_t flags;                   /* bit 0 = 插著、可以用 */
} __attribute__((packed));

static int same(const char *a, const char *b, uint32_t n) {
    while (n && *a == *b) {
        a++, b++, n--;
    }
    return n == 0;
}

static int sum_ok(const void *p, uint32_t n) {
    const uint8_t *b = p;
    uint8_t sum = 0;
    while (n--) {
        sum = (uint8_t)(sum + *b++);
    }
    return sum == 0;
}

static void window_close(void) {
    for (uint32_t i = 0; i < WINDOW_PAGES; i++) {
        unmap_page(WINDOW + i * PAGE_SIZE);
    }
}

/* window：把窗口對到實體位址 phys 起的 len bytes，回傳可以讀的指標；太長或沒有頁框給 page table 回 0。
 *  窗口只有一個：下一次呼叫之後，上一次拿到的指標就不能用了。 */
static const void *window(uint32_t phys, uint32_t len) {
    uint32_t off = phys % PAGE_SIZE;
    if (len > WINDOW_PAGES * PAGE_SIZE - off || phys + len < phys) {
        return 0;
    }
    for (uint32_t i = 0; i * PAGE_SIZE < off + len; i++) {
        if (map_page(WINDOW + i * PAGE_SIZE, phys - off + i * PAGE_SIZE, 0) != 0) {   /* 唯讀 */
            return 0;
        }
    }
    return (const void *)(WINDOW + off);
}

/* table：phys 那裡有一張簽名是 sig、檢查和對的表嗎；有就讓窗口停在它上面 */
static const struct sdt *table(uint32_t phys, const char *sig) {
    const struct sdt *t = window(phys, sizeof *t);        /* 先看標頭才知道有多長 */
    if (!t || !same(t->sig, sig, 4) || t->length < sizeof *t) {
        return 0;
    }
    uint32_t len = t->length;
    t = window(phys, len);
    return t && sum_ok(t, len) ? t : 0;
}

static const struct rsdp *scan(uint32_t from, uint32_t to) {
    for (uint32_t a = from; a + sizeof(struct rsdp) <= to; a += 16) {
        const struct rsdp *r = (const struct rsdp *)a;
        if (same(r->sig, "RSD PTR ", 8) && sum_ok(r, sizeof *r)) {
            return r;
        }
    }
    return 0;
}

static const struct sdt *find_madt(const struct rsdp *r) {
    const struct sdt *rsdt = table(r->rsdt, "RSDT");
    uint32_t n = rsdt ? (rsdt->length - sizeof *rsdt) / 4 : 0;
    for (uint32_t i = 0; i < n; i++) {
        rsdt = table(r->rsdt, "RSDT");                    /* 窗口剛才拿去看別的表了 */
        const struct sdt *t = table(((const uint32_t *)(rsdt + 1))[i], "APIC");
        if (t) {
            return t;
        }
    }
    return 0;
}

int acpi_find_cpus(struct acpi_cpus *out, uint8_t *ids, uint32_t max) {
    uint32_t ebda = (uint32_t)*(const uint16_t *)0x40E << 4;   /* BIOS 把 EBDA 的段位址放在這裡 */
    const struct rsdp *r = ebda >= 0x80000 && ebda < 0xA0000 ? scan(ebda, ebda + 1024) : 0;
    if (!r) {
        r = scan(0xE0000, 0x100000);
    }
    const struct sdt *madt = r ? find_madt(r) : 0;
    if (!madt) {
        window_close();
        return -1;
    }
    out->lapic = *(const uint32_t *)(madt + 1);
    out->count = 0;
    const uint8_t *p = (const uint8_t *)(madt + 1) + 8, *end = (const uint8_t *)madt + madt->length;
    while (p + 2 <= end && p[1] >= 2 && p + p[1] <= end) {     /* 長度小於 2 的一項會讓這裡永遠走不完 */
        const struct madt_cpu *c = (const struct madt_cpu *)p;
        if (c->type == 0 && c->length >= sizeof *c && (c->flags & 1)) {
            if (out->count < max) {
                ids[out->count] = c->apic_id;
            }
            out->count++;
        }
        p += p[1];
    }
    window_close();
    vga_write("acpi: RSDP at ");
    print_hex32((uint32_t)r);
    vga_write(", RSDT at ");
    print_hex32(r->rsdt);
    vga_write("; MADT lists ");
    print_dec(out->count);
    vga_write(out->count == 1 ? " CPU, local APIC at " : " CPUs, local APIC at ");
    print_hex32(out->lapic);
    vga_putchar('\n');
    return 0;
}
