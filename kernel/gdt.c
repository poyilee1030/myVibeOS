/* =============================================================================
 * gdt.c — 新的 GDT、TSS 與進入 ring 3（Step 14）
 * =============================================================================
 *
 * 【描述符的 access byte】（Step 3 的 0x9A / 0x92 是 DPL=0 的版本）
 *      bit 7 P（存在）  bit 6–5 DPL（誰能用）  bit 4 S（1 = code/data，0 = 系統描述符，例如 TSS）
 *      bit 3–0 type     code 1010 = 可執行可讀；data 0010 = 可讀寫；32-bit TSS 1001 = 可用
 *      kernel code 0x9A  kernel data 0x92  user code 0xFA  user data 0xF2  TSS 0x89
 *  flags（limit 的高 4 位旁邊）0xC = G（limit 以 4 KB 為單位）+ D（32-bit）；TSS 用 0x0（limit 以 byte 計）。
 *
 * 【TSS 在這裡只做一件事】Intel 原本拿 TSS 做硬體 task switch，我們不用（Step 13 的 task_switch 是軟體的）。
 *  唯一要的是 ss0 / esp0：CPU 在 ring 3 執行時遇到中斷或例外，要先換到 ring 0 的堆疊才能推框架，
 *  它從 TSS 的 ss0:esp0 拿。所以每次換 task，都要把 esp0 改成那個 task 的 kernel 堆疊頂（task.c）。
 * ========================================================================== */

#include "gdt.h"
#include "smp.h"

struct gdt_entry {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  flags_limit;     /* 高 4 位 flags、低 4 位 limit[19:16] */
    uint8_t  base_high;
} __attribute__((packed));

struct gdt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

/* 32-bit TSS 的排列（Intel SDM Vol.3 7.2.1）。用到的只有 ss0、esp0、iomap_base。 */
struct tss {
    uint32_t prev, esp0, ss0, esp1, ss1, esp2, ss2;
    uint32_t cr3, eip, eflags, eax, ecx, edx, ebx, esp, ebp, esi, edi;
    uint32_t es, cs, ss, ds, fs, gs, ldt;
    uint16_t trap, iomap_base;
} __attribute__((packed));

/* Step 40：GDT 大家共用一份，TSS 每顆 CPU 一個：ltr 會把那一格標成「使用中」，第二顆再 ltr 同一格就是 #GP；
 * 而且 esp0 本來就不能一樣，兩顆同時從 ring 3 進來，會寫在同一塊堆疊上。 */
#define FIRST_TSS 5
static struct gdt_entry gdt[FIRST_TSS + MAX_CPUS];
static struct gdt_ptr   gdtp;
static struct tss       tss[MAX_CPUS];

static void set_entry(int i, uint32_t base, uint32_t limit, uint8_t access, uint8_t flags) {
    gdt[i].limit_low   = (uint16_t)(limit & 0xFFFF);
    gdt[i].base_low    = (uint16_t)(base & 0xFFFF);
    gdt[i].base_mid    = (uint8_t)((base >> 16) & 0xFF);
    gdt[i].access      = access;
    gdt[i].flags_limit = (uint8_t)((flags << 4) | ((limit >> 16) & 0x0F));
    gdt[i].base_high   = (uint8_t)((base >> 24) & 0xFF);
}

void gdt_init(void) {
    set_entry(0, 0, 0, 0, 0);                         /* null */
    set_entry(1, 0, 0xFFFFF, 0x9A, 0xC);              /* 0x08 kernel code */
    set_entry(2, 0, 0xFFFFF, 0x92, 0xC);              /* 0x10 kernel data */
    set_entry(3, 0, 0xFFFFF, 0xFA, 0xC);              /* 0x18 user code（DPL 3）*/
    set_entry(4, 0, 0xFFFFF, 0xF2, 0xC);              /* 0x20 user data（DPL 3）*/

    gdtp.limit = sizeof(gdt) - 1;
    gdtp.base  = (uint32_t)&gdt;
    gdt_load(0, 0x90000);                             /* pid 0 的開機堆疊頂；換 task 時更新 */
}

void gdt_load(uint32_t cpu, uint32_t esp0) {
    struct tss *t = &tss[cpu];
    t->ss0        = KERNEL_DS;
    t->esp0       = esp0;
    t->iomap_base = sizeof(*t);                       /* 沒有 I/O 權限表：ring 3 的 in/out 一律 #GP */
    set_entry(FIRST_TSS + (int)cpu, (uint32_t)t, sizeof(*t) - 1, 0x89, 0x0);   /* 0x28 起，每顆 CPU 一格 */

    __asm__ volatile (
        "lgdt %0\n\t"
        "mov $0x10, %%ax\n\t"                         /* 段暫存器裡快取著舊表的描述符：重新載入 */
        "mov %%ax, %%ds\n\t"
        "mov %%ax, %%es\n\t"
        "mov %%ax, %%fs\n\t"
        "mov %%ax, %%gs\n\t"
        "mov %%ax, %%ss\n\t"
        "ljmp $0x08, $1f\n"                           /* CS 只能用 far jump 重新載入 */
        "1:\n\t"
        "ltr %w1"                                     /* 告訴這顆 CPU：它的 TSS 在哪一格 */
        : : "m"(gdtp), "c"(TSS_SEL + 8 * cpu) : "eax", "memory");
}

void tss_set_kernel_stack(uint32_t esp0) {
    tss[cpu_id()].esp0 = esp0;
}

/* enter_user：用 iret「返回」到一個從來沒去過的 ring 3。
 *  CPU 只有在 iret 發現目標 CS 的 RPL 比目前的 CPL 低權限時，才會多彈出 esp 與 ss，
 *  所以我們手動在堆疊上排出一份「從 ring 3 進來時 CPU 會推的框架」：
 *      ss（user data 0x23）  esp（使用者堆疊）  eflags（IF=1）  cs（user code 0x1B）  eip（程式進入點）
 *  資料段暫存器 iret 不管，先自己換成 user data。 */
__asm__ (
    ".text\n"                        /* 明講放在 .text：檔案層級的 asm 會落在 gcc 當時所在的 section */
    ".global enter_user\n"
    "enter_user:\n\t"
    "cli\n\t"                         /* 放掉大鎖到 iret 之間不能被中斷：handler 會以為 ring 0 都拿著（Step 41）*/
    "call klock_release\n\t"
    "mov 4(%esp), %ecx\n\t"          /* eip */
    "mov 8(%esp), %edx\n\t"          /* esp */
    "mov $0x23, %ax\n\t"
    "mov %ax, %ds\n\t"
    "mov %ax, %es\n\t"
    "mov %ax, %fs\n\t"
    "mov %ax, %gs\n\t"
    "pushl $0x23\n\t"                /* ss */
    "pushl %edx\n\t"                 /* esp */
    "pushfl\n\t"
    "orl $0x200, (%esp)\n\t"         /* eflags：IF=1，ring 3 也要收得到計時器 */
    "pushl $0x1B\n\t"                /* cs */
    "pushl %ecx\n\t"                 /* eip */
    "iret\n"
    ".previous\n"
);
