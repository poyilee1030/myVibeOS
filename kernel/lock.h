/* =============================================================================
 * lock.h — spinlock 與大鎖（Step 41）
 * =============================================================================
 *  關中斷只管得到自己這一顆 CPU。要擋住別顆，得用一格大家都看得到的記憶體，加上原子指令。
 *
 *  spinlock  拿不到就一直試。拿著的時候中斷一定要關著、不能睡：別顆 CPU 正在空轉等你。
 *  大鎖      一把保護整個 kernel 的 spinlock。規則只有一條：「在 ring 0 就拿著它」。
 *            從 ring 3 進來時拿，回 ring 3 之前放；hlt 之前放，醒來再拿。
 *            鎖跟著 CPU 走，不跟著 task 走：schedule 換 task 時不用動它。
 * ========================================================================== */
#ifndef LOCK_H
#define LOCK_H

#include "types.h"

struct spinlock {                     /* 全部是 0 = 沒有人拿著 */
    volatile uint32_t taken;
    volatile uint32_t cpu;            /* 誰拿著：第幾顆 + 1。只用來抓「自己等自己」與「放了別人的」*/
};

/* 呼叫時中斷要關著；用錯了會印出來停機 */
void spin_lock(struct spinlock *l);
void spin_unlock(struct spinlock *l);

struct regs;
void klock_acquire(void);
void klock_release(void);
void klock_enter(const struct regs *r);   /* 中斷、例外、system call 的入口（isr_stubs.S）：被打斷的那邊沒有拿著，就拿 */
void klock_exit(const struct regs *r);    /* 出口：要回去的那邊不該拿著，就放 */

void klock_stop(uint32_t n);              /* 拿著大鎖叫第 n 顆停在門口（Step 42）：回來之後它不在 ring 3 了，進來時會先清 TLB */

void cpu_idle(void);                  /* 放掉大鎖、hlt 到下一個中斷、再拿回來（isr_stubs.S；中斷要關著）*/

#endif /* LOCK_H */
