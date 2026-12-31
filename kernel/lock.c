/* =============================================================================
 * lock.c — spinlock 與大鎖（Step 41）
 * =============================================================================
 *  xchg 把暫存器和記憶體的值對調，讀與寫之間別的 CPU 插不進來（硬體保證，不用另外寫 lock）。
 *  所以「換到 0」就是「剛才沒有人拿著，而且現在是我的」。用兩條一般的指令（先讀、再寫 1）做不到：
 *  兩顆可以同時讀到 0。
 *
 *  換不到就先只用讀的看，看到 0 再換：xchg 每次都要獨佔那一格快取，大家一直 xchg，連拿著的人都會變慢。
 *  pause 告訴 CPU 這是在空轉（省電，也讓同一個核心的另一條執行緒先跑）。
 * ========================================================================== */

#include "lock.h"
#include "isr.h"
#include "paging.h"
#include "smp.h"
#include "vga.h"

static struct spinlock kernel_lock;
extern const uint8_t cpu_idle_wake[];                /* isr_stubs.S：hlt 的下一條指令 */

static void lock_panic(const char *why) {
    vga_write("spinlock: PANIC: ");
    vga_write(why);
    for (;;) __asm__ volatile ("cli; hlt");
}

static inline uint32_t xchg(volatile uint32_t *p, uint32_t v) {
    __asm__ volatile ("xchg %0, %1" : "+r"(v), "+m"(*p) : : "memory");
    return v;
}

/* 拿著的時候來一個中斷，handler 也要同一把，就永遠等下去。拿與放都查：漏了關中斷的地方，第一次跑到就會說，不用等到剛好撞上 */
static void need_irq_off(void) {
    uint32_t flags;
    __asm__ volatile ("pushf; pop %0" : "=r"(flags));
    if (flags & 0x200) {
        lock_panic("used with interrupts on\n");
    }
}

void spin_lock(struct spinlock *l) {
    uint32_t me = cpu_id() + 1;
    need_irq_off();
    if (l->cpu == me) {
        lock_panic("taken twice by the same CPU\n");
    }
    while (xchg(&l->taken, 1)) {
        while (l->taken) {
            __asm__ volatile ("pause");
        }
    }
    l->cpu = me;
}

void spin_unlock(struct spinlock *l) {
    need_irq_off();
    if (l->cpu != cpu_id() + 1) {
        lock_panic("released by a CPU that does not hold it\n");
    }
    l->cpu = 0;
    __asm__ volatile ("" : : : "memory");            /* 鎖裡面的寫入不能被編譯器搬到放掉之後。x86 的 CPU 自己不會把寫入的順序調過來 */
    l->taken = 0;
}

static volatile uint32_t at_door[MAX_CPUS], stale[MAX_CPUS];   /* 第 n 顆在等大鎖；它的 TLB 要清（拿著大鎖的人設）*/

void klock_acquire(void) {
    uint32_t n = cpu_id();
    at_door[n] = 1;
    spin_lock(&kernel_lock);
    at_door[n] = 0;
    if (stale[n]) {
        stale[n] = 0;
        paging_flush();
    }
}

/* klock_stop：在 ring 3 的人中斷一定開著，送一個 VEC_KICK，它就會走到 klock_enter，等我們手上的這一把。
 *  我們放掉之前它進不來，也回不去 ring 3，所以可以放心改它正在用的 page table。不用等它回答：站在門口就是回答 */
void klock_stop(uint32_t n) {
    stale[n] = 1;
    if (!at_door[n]) {
        smp_kick(n);
    }
    while (!at_door[n]) {
        __asm__ volatile ("pause");
    }
}

void klock_release(void) {
    spin_unlock(&kernel_lock);
}

/* inside：被打斷的地方拿著大鎖嗎。ring 0 都拿著，只有一個例外：在 cpu_idle 裡 hlt 著的 */
static int inside(const struct regs *r) {
    return (r->cs & 3) == 0 && r->eip != (uint32_t)cpu_idle_wake;
}

void klock_enter(const struct regs *r) {
    if (!inside(r)) {
        klock_acquire();
    }
}

void klock_exit(const struct regs *r) {
    if (!inside(r)) {
        klock_release();
    }
}
