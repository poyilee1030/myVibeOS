/* =============================================================================
 * smp.h — 不只一顆 CPU（Step 40：把其他的叫醒；Step 41：它們可以進 kernel；Step 42：一起跑行程）
 * =============================================================================
 *  第 0 顆永遠是開機的那一顆（BSP）。其他的（AP）開機時停著，smp_init 一顆一顆叫起來。
 * ========================================================================== */
#ifndef SMP_H
#define SMP_H

#include "types.h"
#include "gdt.h"

#define MAX_CPUS      8               /* GDT 裡留了這麼多格 TSS */
#define CPU_STACK     4096u           /* 每顆 AP 自己的 kernel 堆疊（從 heap 拿）*/

struct cpu {
    uint8_t  apic_id;
    volatile int up;                  /* 報到了 */
    volatile uint32_t tick_counts;    /* 它的 local APIC timer 一個 tick 數多少；0 = 還沒量好（Step 42）*/
    uint8_t *stack;                   /* 第 0 顆是 0：它用開機堆疊。後面接著 4 KB，複製頁用的（paging_cpu）*/
    /* 每一顆自己讀回來的，不是別人替它寫的 */
    uint8_t  own_id;
    uint32_t cr0, cr3, tr, esp, gdt, idt;
};

void smp_init(void);                  /* 找出有幾顆、一顆一顆叫醒、印出來。要在分頁、GDT、heap、計時器之後 */
int  smp_start(uint32_t n, struct cpu *c, uint32_t ticks);   /* 叫醒 c->apic_id 那一顆當第 n 顆，最多等 ticks；0 = 報到了，-1 = 沒有回答（堆疊已經還掉）*/
void smp_kick(uint32_t n);            /* 送一個中斷給第 n 顆：它閒著就會醒，在 ring 3 就會進 kernel（Step 42）*/

/* cpu_id：現在這行程式在第幾顆上跑。TR 每一顆都不一樣（Step 40：第 n 顆是 0x28 + 8n），讀它比讀 local APIC 的暫存器快，
 *  沒有 ACPI 的機器也能用。gdt_init 之前 TR 是 0，那時只有一顆。中斷要關著：不然問完就可能被換到別顆去。 */
static inline uint32_t cpu_id(void) {
    uint16_t tr;
    __asm__ volatile ("str %0" : "=r"(tr));
    return tr < TSS_SEL ? 0 : (uint32_t)(tr - TSS_SEL) / 8;
}
void     smp_halt_others(void);          /* 停機之前：別顆都停下來。不會再回來（Step 52）*/
uint32_t smp_count(void);             /* 起來了幾顆，含第 0 顆 */
const struct cpu *smp_cpu(uint32_t n);

#endif /* SMP_H */
