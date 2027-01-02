/* =============================================================================
 * elf.c — 載入 32-bit ELF 執行檔（Step 17）
 * =============================================================================
 *
 * 【只登記，不讀內容】（Step 35）讀標頭、驗證每一個欄位，替每個 PT_LOAD 段登記一格 VMA：這一段位址的內容
 *    是檔案的哪一段、可不可以寫。一頁都不讀；程式跑到哪一頁，#PF 才去讀那一頁（vm.c 的 vm_fault）。
 *    p_memsz 比 p_filesz 多的部分（.bss）不在檔案的範圍裡，配頁時自然是 0。
 *  唯一當場配的是堆疊最上面一頁：argc、argv 要先排進去。寫的是「還沒開始跑的程式」的頁，所以要切過去它的 CR3；
 *  這段時間關中斷：中途被換走的話，schedule 會把 CR3 換成「目前這個 task 的」，回來時就寫錯地方了。
 *
 * 【不信任檔案】ELF 是使用者給的資料，每個欄位都可能是壞的：magic、class、machine、
 *  program header 表是否在檔案裡、filesz ≤ memsz、段是否整個落在使用者區（加法溢位也算）、
 *  段的資料是否在檔案裡、進入點是否落在某個可執行的段。檢查全部在登記之前做完。
 * ========================================================================== */

#include "elf.h"
#include "paging.h"
#include "pmm.h"
#include "file.h"
#include "io.h"
#include "process.h"
#include "task.h"
#include "print.h"
#include "vga.h"
#include "vm.h"

#define MAX_PHDRS     (VM_MAPS - VM_SEGMENTS)   /* 每一段一格 VMA */

/* 印「elf: 檔名: 原因」（原因中間可以夾一個十六進位的數字）、回 -1 */
static int fail(const struct file *f, const char *why, int has_v, uint32_t v, const char *more) {   /* 回 ELF_BAD */
    vga_write("elf: ");
    vga_write(f->f.name);
    vga_write(": ");
    vga_write(why);
    if (has_v) {
        print_hex32(v);
        vga_write(more);
    }
    vga_putchar('\n');
    return ELF_BAD;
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

int elf_load(struct file *f, struct vm *vm, const struct exec_args *args, struct elf_image *img) {
    struct elf_header h;
    struct elf_phdr ph[MAX_PHDRS];

    /* ① 標頭 */
    if (file_read_at(f, 0, &h, sizeof h) != (int)sizeof h ||
        h.ident[0] != 0x7F || h.ident[1] != 'E' || h.ident[2] != 'L' || h.ident[3] != 'F') {
        return fail(f, "not an ELF file (bad magic)", 0, 0, "");
    }
    if (h.ident[4] != 1 || h.ident[5] != 1) return fail(f, "not 32-bit little-endian", 0, 0, "");
    if (h.type != 2 || h.machine != 3) return fail(f, "not an i386 executable", 0, 0, "");
    if (h.phentsize != sizeof(struct elf_phdr) || h.phnum == 0 || h.phnum > MAX_PHDRS) {
        return fail(f, "bad program header table", 0, 0, "");
    }
    uint32_t phbytes = (uint32_t)h.phnum * sizeof(struct elf_phdr);
    if (file_read_at(f, h.phoff, ph, phbytes) != (int)phbytes) return fail(f, "program headers past the end of the file", 0, 0, "");

    /* ② 每一個 PT_LOAD 段：先全部檢查，一格都不登記 */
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
        if (p->offset + p->filesz < p->offset || p->offset + p->filesz > f->f.size) {
            return fail(f, "segment data past the end of the file", 0, 0, "");
        }
        if (h.entry >= p->vaddr && h.entry < end && (p->flags & 1)) entry_ok = 1;
        if (end > top) top = end;
        nload++;
    }
    if (nload == 0) return fail(f, "no PT_LOAD segment", 0, 0, "");
    if (!entry_ok) return fail(f, "entry point ", 1, h.entry, " is not in an executable segment");

    /* ③ 登記每一段。一頁只能屬於一段，所以兩段共用一頁的檔案不收（user/elf.ld 連出來的每一段都從新的一頁開始）*/
    uint32_t brk = (top + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    const struct vm_area stack = { .start = USER_STACK_LOW, .end = USER_STACK_TOP, .flags = VM_WRITE };
    const struct vm_area heap = { .start = brk, .end = brk, .flags = VM_WRITE };
    int e = vm_add(vm, VM_STACK, &stack);
    if (e == 0) e = vm_add(vm, VM_HEAP, &heap);
    for (uint32_t i = 0; i < h.phnum && e == 0; i++) {
        const struct elf_phdr *p = &ph[i];
        if (p->type != PT_LOAD || p->memsz == 0) continue;
        const struct vm_area a = { .start = p->vaddr, .end = p->vaddr + p->memsz, .flags = p->flags & PF_W ? VM_WRITE : 0,
                                   .file = f, .data = p->vaddr, .data_end = p->vaddr + p->filesz, .off = p->offset };
        e = vm_add(vm, VM_SEGMENTS + (int)i, &a);
    }
    if (e == VM_OVERLAP) return fail(f, "two segments share a page", 0, 0, "");

    /* ④ 切過去新的位址空間，把 argc、argv、字串寫進它的堆疊（Step 24）。堆疊不是檔案，配這一頁不會睡 */
    if (e == 0) {
        uint32_t irq = irq_save();
        paging_switch(vm->pd);
        e = vm_fault(vm, USER_STACK_PAGE, 1);
        if (e == 0) img->esp = push_args(args);
        paging_switch(task_pd(task_current()));
        irq_restore(irq);
    }
    if (e != 0) {
        fail(f, "out of memory", 0, 0, "");
        return ELF_NO_MEMORY;
    }
    img->entry = h.entry;
    img->segments = nload;
    return 0;
}
