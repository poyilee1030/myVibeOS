/* =============================================================================
 * elf.c — 載入 32-bit ELF 執行檔（Step 17）
 * =============================================================================
 *
 * 【兩趟】
 *  第一趟（目前的位址空間）：讀標頭、驗證每一個欄位，替每個 PT_LOAD 段與使用者堆疊在新的
 *    page directory 裡配頁、映射。這一趟不寫任何使用者的頁，所以不用切 CR3。
 *  第二趟（切到新的位址空間）：把新配的頁清成 0，再用 fat_read 把每一段直接讀進它的虛擬位址。
 *    p_memsz 比 p_filesz 多的部分（.bss）已經是 0。
 *  第二趟要關中斷：中途被換走的話，schedule 會把 CR3 換成「目前這個 task 的」，回來時就寫錯地方了。
 *  Step 18 起 CR0.WP 開著，kernel 也寫不進唯讀的頁：第一趟一律映射成可寫，第二趟讀完之後
 *  才把不可寫的段（text）的頁改回唯讀。
 *
 * 【不信任檔案】ELF 是使用者給的資料，每個欄位都可能是壞的：magic、class、machine、
 *  program header 表是否在檔案裡、filesz ≤ memsz、段是否整個落在使用者區（加法溢位也算）、
 *  段的資料是否在檔案裡、進入點是否落在某個可執行的段。檢查全部在配頁之前做完。
 * ========================================================================== */

#include "elf.h"
#include "paging.h"
#include "pmm.h"
#include "io.h"
#include "task.h"
#include "print.h"
#include "vga.h"

#define MAX_PHDRS     8
#define MAX_NEW_PAGES 64                /* 一個程式最多 256 KB（加堆疊）*/

/* 印「elf: 檔名: 原因」（原因中間可以夾一個十六進位的數字）、回 -1 */
static int fail(const struct fat_file *f, const char *why, int has_v, uint32_t v, const char *more) {   /* 回 ELF_BAD */
    vga_write("elf: ");
    vga_write(f->name);
    vga_write(": ");
    vga_write(why);
    if (has_v) {
        print_hex32(v);
        vga_write(more);
    }
    vga_putchar('\n');
    return ELF_BAD;
}

struct new_list {                         /* 這次新配、還沒清 0 的頁（虛擬位址）；放在呼叫者的堆疊上，兩個 task 同時載入也不會互踩 */
    uint32_t page[MAX_NEW_PAGES];
    uint32_t n;
};

/* page_writable：page 這一頁有沒有被某個可寫（PF_W）的 PT_LOAD 段蓋到。
 *  兩段共用一頁時（例如 data 段沒對齊到下一頁），那一頁要留著可寫，不然 data 寫不進去。 */
static int page_writable(const struct elf_phdr *ph, uint32_t n, uint32_t page) {
    for (uint32_t i = 0; i < n; i++) {
        const struct elf_phdr *p = &ph[i];
        if (p->type == PT_LOAD && p->memsz && (p->flags & PF_W) &&
            page < p->vaddr + p->memsz && page + PAGE_SIZE > p->vaddr) {
            return 1;
        }
    }
    return 0;
}

/* 確保 [lo, hi) 的每一頁在 pd 裡都有映射；新配的記下來，第二趟清 0。已經有的（兩段共用一頁）只補權限 */
static int map_range(uint32_t pd, uint32_t lo, uint32_t hi, uint32_t flags, struct new_list *nl) {
    for (uint32_t v = lo & ~0xFFFu; v < hi; v += PAGE_SIZE) {
        uint32_t pte = pd_lookup(pd, v);
        if (pte & PG_PRESENT) {
            if (pd_map(pd, v, pte, (pte | flags) & 0xFFF) != 0) return -1;
            continue;
        }
        if (nl->n == MAX_NEW_PAGES) return -1;
        uint32_t frame = pmm_alloc_user_frame();   /* Step 24：4 MB 以上的頁框；低處留給 page table */
        if (!frame) return -1;
        if (pd_map(pd, v, frame, flags) != 0) {
            pmm_free_frame(frame);
            return -1;
        }
        nl->page[nl->n++] = v;
    }
    return 0;
}

/* push_args（Step 24）：把參數排進使用者堆疊頁的頂端，回傳進入時的 esp。目前的 CR3 要已經是新程式的那一份。
 *  由高往低：字串、（對齊的空隙）、argv[argc] = 0、argv[argc-1] … argv[0]、argc ← esp（16 的倍數）
 *  argv[i] 是「字串在使用者堆疊上的位址」，不是 kernel 緩衝區的位址：ring 3 讀不到後者。
 *  最多 256 + 4 × 10 + 對齊 bytes，一頁一定放得下。 */
static uint32_t push_args(const struct exec_args *a) {
    uint32_t text = USER_STACK_TOP - a->len;
    char *dst = (char *)text;
    for (uint32_t i = 0; i < a->len; i++) {
        dst[i] = a->text[i];
    }
    uint32_t esp = (text - 4 * (a->argc + 2)) & ~15u;
    uint32_t *w = (uint32_t *)esp;
    w[0] = a->argc;
    for (uint32_t i = 0; i < a->argc; i++) {
        w[1 + i] = text + a->off[i];
    }
    w[1 + a->argc] = 0;
    return esp;
}

int elf_load(const struct fat_file *f, uint32_t pd, const struct exec_args *args, struct elf_image *img) {
    struct elf_header h;
    struct elf_phdr ph[MAX_PHDRS];
    struct new_list nl;

    /* ① 標頭 */
    if (fat_read(f, 0, &h, sizeof h) != (int)sizeof h ||
        h.ident[0] != 0x7F || h.ident[1] != 'E' || h.ident[2] != 'L' || h.ident[3] != 'F') {
        return fail(f, "not an ELF file (bad magic)", 0, 0, "");
    }
    if (h.ident[4] != 1 || h.ident[5] != 1) return fail(f, "not 32-bit little-endian", 0, 0, "");
    if (h.type != 2 || h.machine != 3) return fail(f, "not an i386 executable", 0, 0, "");
    if (h.phentsize != sizeof(struct elf_phdr) || h.phnum == 0 || h.phnum > MAX_PHDRS) {
        return fail(f, "bad program header table", 0, 0, "");
    }
    uint32_t phbytes = (uint32_t)h.phnum * sizeof(struct elf_phdr);
    if (fat_read(f, h.phoff, ph, phbytes) != (int)phbytes) return fail(f, "program headers past the end of the file", 0, 0, "");

    /* ② 每一個 PT_LOAD 段：先全部檢查，一頁都不配 */
    uint32_t nload = 0, top = 0;
    int entry_ok = 0;
    for (uint32_t i = 0; i < h.phnum; i++) {
        const struct elf_phdr *p = &ph[i];
        if (p->type != PT_LOAD || p->memsz == 0) continue;
        if (p->filesz > p->memsz) return fail(f, "segment with filesz > memsz", 0, 0, "");
        uint32_t end = p->vaddr + p->memsz;
        if (p->vaddr < USER_SPACE_START || end < p->vaddr || end > USER_HEAP_LIMIT) {
            return fail(f, "segment at ", 1, p->vaddr, " is outside user space");
        }
        if (p->offset + p->filesz < p->offset || p->offset + p->filesz > f->size) {
            return fail(f, "segment data past the end of the file", 0, 0, "");
        }
        if (h.entry >= p->vaddr && h.entry < end && (p->flags & 1)) entry_ok = 1;
        if (end > top) top = end;
        nload++;
    }
    if (nload == 0) return fail(f, "no PT_LOAD segment", 0, 0, "");
    if (!entry_ok) return fail(f, "entry point ", 1, h.entry, " is not in an executable segment");

    /* ③ 第一趟：配頁、映射。Step 18：先全部映射成可寫（kernel 要把資料讀進去），⑤ 再把 text 改回唯讀 */
    nl.n = 0;
    for (uint32_t i = 0; i < h.phnum; i++) {
        const struct elf_phdr *p = &ph[i];
        if (p->type != PT_LOAD || p->memsz == 0) continue;
        if (map_range(pd, p->vaddr, p->vaddr + p->memsz, PG_USER | PG_WRITE, &nl) != 0) {
            fail(f, "out of memory", 0, 0, "");
            return ELF_NO_MEMORY;
        }
    }
    if (map_range(pd, USER_STACK_PAGE, USER_STACK_PAGE + PAGE_SIZE, PG_USER | PG_WRITE, &nl) != 0) {
        fail(f, "out of memory", 0, 0, "");   /* 使用者堆疊：使用者區的最後一頁，esp 從 0x40400000 往下長 */
        return ELF_NO_MEMORY;
    }

    /* ④ 第二趟：切到新的位址空間，清 0、讀進來 */
    int ok = 1;
    uint32_t irq = irq_save();
    paging_switch(pd);
    for (uint32_t i = 0; i < nl.n; i++) {
        uint32_t *w = (uint32_t *)nl.page[i];
        for (uint32_t k = 0; k < PAGE_SIZE / 4; k++) w[k] = 0;
    }
    for (uint32_t i = 0; i < h.phnum && ok; i++) {
        const struct elf_phdr *p = &ph[i];
        if (p->type != PT_LOAD || p->memsz == 0 || p->filesz == 0) continue;
        ok = fat_read(f, p->offset, (void *)p->vaddr, p->filesz) == (int)p->filesz;
    }
    /* ⑤ Step 18：資料讀完了，不可寫的段改回唯讀（沒有被可寫的段蓋到的頁才改）。
     * 目前的 CR3 就是 pd，pd_map 會順便 invlpg，TLB 裡「可寫」的舊翻譯不會留下來。 */
    int protected_ok = 1;
    for (uint32_t i = 0; i < h.phnum && ok; i++) {
        const struct elf_phdr *p = &ph[i];
        if (p->type != PT_LOAD || p->memsz == 0 || (p->flags & PF_W)) continue;
        for (uint32_t v = p->vaddr & ~0xFFFu; v < p->vaddr + p->memsz; v += PAGE_SIZE) {
            uint32_t pte = pd_lookup(pd, v);
            if (!page_writable(ph, h.phnum, v) && pd_map(pd, v, pte, pte & 0xFFF & ~PG_WRITE) != 0) {
                protected_ok = 0;
            }
        }
    }
    if (ok) {
        img->esp = push_args(args);      /* Step 24：趁 CR3 還是新程式的，把 argc、argv、字串寫進它的堆疊 */
    }
    paging_switch(task_current()->cr3);
    irq_restore(irq);
    if (!ok) return fail(f, "cannot read a segment", 0, 0, "");
    if (!protected_ok) return fail(f, "cannot make a segment read-only", 0, 0, "");

    img->entry = h.entry;
    img->segments = nload;
    img->brk = (top + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    return 0;
}
