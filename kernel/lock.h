/* =============================================================================
 * lock.h — spinlock 與大鎖（Step 41）
 * =============================================================================
 *  關中斷只管得到自己這一顆 CPU。要擋住別顆，得用一格大家都看得到的記憶體，加上原子指令。
 *
 *  spinlock  拿不到就一直試。拿著的時候中斷一定要關著、不能睡：別顆 CPU 正在空轉等你。
 *  大鎖      一把保護整個 kernel 的 spinlock。規則只有一條：「在 ring 0 就拿著它」。
 *            從 ring 3 進來時拿，回 ring 3 之前放；hlt 之前放，醒來再拿。
 *            Step 43 起有例外：只碰自己的東西、或共用的東西有自己的小鎖的，不拿（klock_free）。沒拿的時候中斷一定關著。
 *            鎖跟著 CPU 走；schedule 記得每個 task 走的時候有沒有拿著，回來時補拿或放掉。
 * ========================================================================== */
#ifndef LOCK_H
#define LOCK_H

#include "types.h"

/* 鎖的順序（Step 43）：只能從小的往大的拿。手上已經有同一級或更大的，就是拿錯了，印出來停機。
 *  大家照同一個順序拿，就不會有兩顆各拿著一把、在等對方的那一把。0 = 不排順序（只單獨用的）*/
enum lock_rank {
    RANK_NONE,
    RANK_KERNEL,                      /* 大鎖：檔案系統、網路、行程表、heap、別的行程的 page table */
    RANK_VM,                          /* 一個位址空間的 VMA 表與 page table（vm.c；Step 50）*/
    RANK_COW,                         /* 一個共用的頁框正在被分開（paging.c）*/
    RANK_PIPE,                        /* 一條 pipe 的環（pipe.c）*/
    RANK_SCHED,                       /* task 的環、狀態、每一條 wait queue（task.c）*/
    RANK_PMM,                         /* 頁框的 bitmap 與帳（pmm.c）*/
};

struct spinlock {                     /* 全部是 0 = 沒有人拿著 */
    volatile uint32_t taken;
    volatile uint32_t cpu;            /* 誰拿著：第幾顆 + 1。只用來抓「自己等自己」與「放了別人的」*/
    enum lock_rank rank;
};

/* 呼叫時中斷要關著；用錯了會印出來停機 */
void spin_lock(struct spinlock *l);
void spin_unlock(struct spinlock *l);

struct regs;
void klock_acquire(void);
void klock_release(void);
void klock_enter(const struct regs *r);   /* 中斷、例外、system call 的入口（isr_stubs.S）：從 ring 3 來的才拿，而且有幾種不用（Step 43）*/
void klock_exit(const struct regs *r);    /* 出口：要回 ring 3 而手上有，就放 */
int  klock_mine(void);                    /* 這一顆拿著大鎖嗎（中斷要關著）*/
void klock_need(void);                    /* 沒拿的進來，走到一半發現要用大鎖保護的東西：現在拿。等的時候別人可能改過東西，之前看到的要重看 */
void klock_assert(const char *who);       /* 只能在大鎖裡面用的函式，開頭放這一行：漏拿了就停機 */
void klock_stop(uint32_t n);              /* 拿著大鎖叫第 n 顆停在門口（Step 42）：回來之後它不在 ring 3 了，進來時會先清 TLB */
void klock_stop_others(void);             /* 每一顆都是（Step 43）：改了大家共用的 page table 之後 */
int  klock_at_door(uint32_t n);           /* 第 n 顆在等大鎖嗎 */

extern volatile int klock_only;           /* 1 = 全部都要拿大鎖，和 Step 42 一樣（量快了多少用的）*/
extern volatile int lock_trap;            /* 1 = 順序錯了先不停機，改成設 2（測試用）*/

struct lock_stat { uint32_t held, waited; };   /* 拿著多久、讓別人等了多久，單位 1024 個 CPU 週期 */
#define LOCK_WHY 128                      /* 為了什麼進來：system call 的號碼，或 64 + 中斷向量 */
void lock_measure(int on);                /* 1 = 歸零、開始量；0 = 停 */
struct lock_stat lock_measured(uint32_t why);

/* race_window（Step 50）：放在「看完」與「照看到的去做」之間。平常是 0，什麼都不做；測試設成很大，讓別顆 CPU 一定插得進來 */
extern volatile uint32_t race_spin;
static inline void race_window(void) {
    for (uint32_t i = race_spin; i; i--) __asm__ volatile ("pause");
}

void cpu_idle(void);                  /* 放掉大鎖、hlt 到下一個中斷、再拿回來（isr_stubs.S；中斷要關著）*/

#endif /* LOCK_H */
