/* =============================================================================
 * smp.c — 叫醒其他的 CPU（Step 40）
 * =============================================================================
 *
 * 【順序】INIT（回到剛通電的樣子）→ 等 10 ms → STARTUP（從哪一頁開始跑）→ 等它報到。
 *  沒有回答就再送一次 STARTUP：已經在跑的那一顆會忽略第二個。
 *
 * 【一次一顆】ap_boot.S 只有一格放堆疊、這裡只有一個 waking，所以前一顆報到之後才叫下一顆。
 *  等不到的那一顆，先送 INIT 讓它停回原位，才把堆疊還掉：不然它晚一點醒來，用的就是別人的堆疊。
 *
 * 【報到之前】還沒有拿大鎖（Step 41），kernel 的東西都不能碰：只寫自己的 struct cpu，印字由第 0 顆來。
 *  報到之後拿到大鎖，就可以進 kernel：跑自己的 idle，等別人給它 task。
 * ========================================================================== */

#include "smp.h"
#include "acpi.h"
#include "apic.h"
#include "gdt.h"
#include "heap.h"
#include "idt.h"
#include "io.h"
#include "layout.h"
#include "pmm.h"
#include "lock.h"
#include "isr.h"
#include "paging.h"
#include "print.h"
#include "signal.h"
#include "task.h"
#include "vga.h"

extern uint8_t  ap_start[], ap_end[];                /* ap_boot.S */
extern uint32_t ap_cr3, ap_cr0, ap_stack;
void ap_main(void) __attribute__((noreturn));
void lapic_tick_stub(void), lapic_kick_stub(void), lapic_spurious_stub(void);   /* isr_stubs.S */

#define ANSWER_TICKS 20u                             /* 200 ms：QEMU 裡不到 1 ms，留給很忙的主機 */

static struct cpu cpus[MAX_CPUS];
static uint32_t ncpu = 1;
static struct cpu *waking;                           /* 正在叫的那一顆，與它是第幾顆 */
static uint32_t waking_n;

/* boot_page：ap_boot.S 裡的那一格，搬過去之後在哪裡 */
static uint32_t *boot_page(uint32_t *label) {
    return (uint32_t *)(AP_BOOT_ADDR + ((uint8_t *)label - ap_start));
}

/* read_own：自己這一顆現在是什麼樣子（每一顆都自己跑一次）*/
static void read_own(struct cpu *c) {
    struct { uint16_t limit; uint32_t base; } __attribute__((packed)) gdt, idt;
    uint16_t tr;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(c->cr0));
    __asm__ volatile ("mov %%cr3, %0" : "=r"(c->cr3));
    __asm__ volatile ("mov %%esp, %0" : "=r"(c->esp));
    __asm__ volatile ("str %0" : "=r"(tr));
    __asm__ volatile ("sgdt %0" : "=m"(gdt));
    __asm__ volatile ("sidt %0" : "=m"(idt));
    c->tr = tr;
    c->gdt = gdt.base;
    c->idt = idt.base;
    c->own_id = lapic_id();
}

void ap_main(void) {
    struct cpu *c = waking;
    gdt_load(waking_n, (uint32_t)c->stack + CPU_STACK);     /* 從這裡起 cpu_id() 是對的 */
    idt_load();
    paging_cpu(waking_n, (uint32_t *)(c->stack + CPU_STACK));           /* Step 43：自己登記。第 0 顆先幫忙登記的話，沒有回答的那一次會留下已經還掉的記憶體 */
    read_own(c);
    __asm__ volatile ("" : : : "memory");            /* 上面都寫完了才報到 */
    c->up = 1;
    lapic_on();
    c->tick_counts = lapic_timer();                  /* 中斷還關著：第一個 tick 等到 idle 或 ring 3 才收 */
    klock_acquire();                                 /* 第 0 顆這時拿著；等它 hlt 或回 ring 3 */
    task_cpu_loop((uint32_t)c->stack + CPU_STACK);
}

static int answered(const struct cpu *c, uint32_t ticks) {
    while (!c->up && ticks--) {
        task_sleep(1);
    }
    return c->up;
}

int smp_start(uint32_t n, struct cpu *c, uint32_t ticks) {
    c->up = 0;
    c->tick_counts = 0;
    c->stack = kmalloc(CPU_STACK + PAGE_SIZE);
    if (!c->stack) {
        return -1;
    }
    waking = c;
    waking_n = n;
    *boot_page(&ap_cr3) = paging_kernel_pd();
    __asm__ volatile ("mov %%cr0, %0" : "=r"(*boot_page(&ap_cr0)));
    *boot_page(&ap_stack) = (uint32_t)c->stack + CPU_STACK;

    lapic_ipi(c->apic_id, IPI_INIT);
    task_sleep(2);                                   /* 至少 10 ms：第一個 tick 可能馬上就到 */
    for (int tries = 0; tries < 2; tries++) {
        lapic_ipi(c->apic_id, IPI_STARTUP | (AP_BOOT_ADDR >> 12));
        if (answered(c, ticks)) {
            while (!c->tick_counts) {                /* 它在量自己的計時器，要靠這一顆的 PIT 走（Step 42）*/
                task_sleep(1);
            }
            return 0;
        }
    }
    lapic_ipi(c->apic_id, IPI_INIT);
    task_sleep(2);                                   /* 送出去不等於它停了：現在就還堆疊，它可能還在上面寫 */
    kfree(c->stack);
    c->stack = 0;
    return -1;
}

static void print_cpu(uint32_t n) {
    vga_write("cpu ");
    print_dec(n);
    vga_write(": APIC ID ");
    print_dec(cpus[n].apic_id);
    vga_write(n ? ", woken up, CR0 " : ", the one that booted, CR0 ");
    print_hex32(cpus[n].cr0);
    vga_write(", CR3 ");
    print_hex32(cpus[n].cr3);
    vga_write(", TR 0x");
    print_hex8((uint8_t)cpus[n].tr);
    vga_putchar('\n');
}

void smp_init(void) {
    struct acpi_cpus found;
    uint8_t ids[MAX_CPUS];
    uint32_t want = 1;
    idt_set_gate(VEC_TICK, (uint32_t)lapic_tick_stub);
    idt_set_gate(VEC_KICK, (uint32_t)lapic_kick_stub);
    idt_set_gate(VEC_SPURIOUS, (uint32_t)lapic_spurious_stub);
    for (uint32_t i = 0; i < (uint32_t)(ap_end - ap_start); i++) {
        ((uint8_t *)AP_BOOT_ADDR)[i] = ap_start[i];
    }
    if (acpi_find_cpus(&found, ids, MAX_CPUS) != 0) {
        vga_write("acpi: no tables found, using only this CPU\n");
    } else if (lapic_map(found.lapic) != 0) {
        vga_write("smp: no page table for the local APIC, using only this CPU\n");
    } else {
        want = found.count < MAX_CPUS ? found.count : MAX_CPUS;
        if (found.count > MAX_CPUS) {
            vga_write("smp: this kernel has room for ");
            print_dec(MAX_CPUS);
            vga_write(" CPUs, the rest stay asleep\n");
        }
        cpus[0].apic_id = lapic_id();
        read_own(&cpus[0]);
        cpus[0].up = 1;
        print_cpu(0);
        for (uint32_t i = 0; i < want && ncpu < MAX_CPUS; i++) {   /* 自己不在抄來的那幾個裡時，不能多叫一顆 */
            if (ids[i] == cpus[0].apic_id) {
                continue;                            /* 自己：表上不一定排第一個 */
            }
            cpus[ncpu].apic_id = ids[i];
            if (smp_start(ncpu, &cpus[ncpu], ANSWER_TICKS) != 0) {
                vga_write("smp: no answer from APIC ID ");
                print_dec(ids[i]);
                vga_putchar('\n');
                continue;
            }
            print_cpu(ncpu++);
        }
    }
    if (ncpu > 1) {
        lapic_on();                                  /* 第 0 顆也要收得到 VEC_KICK。計時器不用：它有 PIT */
    }
    vga_write("smp: ");
    print_dec(ncpu);
    vga_write(" of ");
    print_dec(want);
    vga_write(" CPUs up\n");
}

void smp_kick(uint32_t n) {
    lapic_ipi(cpus[n].apic_id, IPI_VECTOR | VEC_KICK);
}

/* 要停機了，別顆也停下來（Step 52）。它們的 ring 3 可能正在畫畫面，不先停住，剛換回來的字型與文字會被像素蓋掉，
 *  而停機之後沒有人會再畫一次。送一個 VEC_KICK：在 ring 3 的馬上進 kernel，不是停在 lapic_handler，就是在門口等大鎖（我們不會再放了）。
 *  在 kernel 裡關著中斷的可能永遠不會來，例如它也要停機了，所以只等一下子；它不畫圖，要回 ring 3 的時候也會先收到這一個 */
static volatile int halting, halted[MAX_CPUS];

void smp_halt_others(void) {
    irq_save();
    uint32_t me = cpu_id();
    halting = 1;
    for (uint32_t n = 0; n < ncpu; n++) {
        if (n != me) smp_kick(n);
    }
    for (uint32_t n = 0; n < ncpu; n++) {
        for (int i = 0; n != me && !halted[n] && !klock_at_door(n) && i < 100000; i++) inb(0x80);   /* 一次大約 1 微秒 */
    }
}

/* lapic_handler（Step 42）：走 local APIC 進來的中斷，由 isr_stubs.S 的 lapic_common 呼叫。
 *  和 irq_handler 做的事一樣，差別是 EOI 要送給 local APIC：送給 8259 的話，這一顆再也收不到下一個。
 *  VEC_KICK 沒有事要做：把它送來的人已經設好 need_resched，或只是要這一顆進 kernel 一趟（klock_stop）*/
void lapic_handler(struct regs *r);

void lapic_handler(struct regs *r) {
    if (halting) {
        halted[cpu_id()] = 1;
        for (;;) __asm__ volatile ("cli; hlt");
    }
    if (r->int_no == VEC_TICK) {
        sched_slice();
    } else {
        sched_kicked();
    }
    lapic_eoi();
    if (sched_need_resched()) {
        schedule();
    }
    signal_deliver(r);
}

uint32_t smp_count(void) {
    return ncpu;
}

const struct cpu *smp_cpu(uint32_t n) {
    return n < ncpu ? &cpus[n] : 0;
}
