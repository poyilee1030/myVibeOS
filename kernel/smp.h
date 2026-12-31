/* =============================================================================
 * smp.h — 不只一顆 CPU（Step 40：把其他的叫醒，報到之後就睡）
 * =============================================================================
 *  第 0 顆永遠是開機的那一顆（BSP）。其他的（AP）開機時停著，smp_init 一顆一顆叫起來。
 * ========================================================================== */
#ifndef SMP_H
#define SMP_H

#include "types.h"

#define MAX_CPUS      8               /* GDT 裡留了這麼多格 TSS */
#define CPU_STACK     4096u           /* 每顆 AP 自己的 kernel 堆疊（從 heap 拿）*/

struct cpu {
    uint8_t  apic_id;
    volatile int up;                  /* 報到了 */
    uint8_t *stack;                   /* 第 0 顆是 0：它用開機堆疊 */
    /* 每一顆自己讀回來的，不是別人替它寫的 */
    uint8_t  own_id;
    uint32_t cr0, cr3, tr, esp, gdt, idt;
};

void smp_init(void);                  /* 找出有幾顆、一顆一顆叫醒、印出來。要在分頁、GDT、heap、計時器之後 */
int  smp_start(uint32_t n, struct cpu *c, uint32_t ticks);   /* 叫醒 c->apic_id 那一顆當第 n 顆，最多等 ticks；0 = 報到了，-1 = 沒有回答（堆疊已經還掉）*/
uint32_t smp_count(void);             /* 起來了幾顆，含第 0 顆 */
const struct cpu *smp_cpu(uint32_t n);

#endif /* SMP_H */
