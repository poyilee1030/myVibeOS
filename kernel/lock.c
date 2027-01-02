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
#include "io.h"
#include "isr.h"
#include "paging.h"
#include "screen.h"
#include "smp.h"
#include "syscall.h"
#include "vga.h"

static struct spinlock kernel_lock = { .rank = RANK_KERNEL };
extern const uint8_t cpu_idle_wake[];                /* isr_stubs.S：hlt 的下一條指令 */
volatile int klock_only, lock_trap;
volatile uint32_t race_spin;
static uint32_t ranks[MAX_CPUS];                     /* 第 n 顆手上有哪幾級的鎖：第 r 個位元 */

static void lock_panic(const char *why) {
    screen_halt();                                   /* Step 52：圖形模式時看不到字 */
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
    if (l->rank && ranks[me - 1] >> l->rank) {       /* 手上有同一級或更後面的 */
        if (!lock_trap) {
            lock_panic("taken in the wrong order\n");
        }
        lock_trap = 2;
    }
    while (xchg(&l->taken, 1)) {
        while (l->taken) {
            __asm__ volatile ("pause");
        }
    }
    l->cpu = me;
    ranks[me - 1] |= l->rank ? 1u << l->rank : 0;
}

void spin_unlock(struct spinlock *l) {
    need_irq_off();
    if (l->cpu != cpu_id() + 1) {
        lock_panic("released by a CPU that does not hold it\n");
    }
    ranks[cpu_id()] &= ~(1u << l->rank);
    l->cpu = 0;
    __asm__ volatile ("" : : : "memory");            /* 鎖裡面的寫入不能被編譯器搬到放掉之後。x86 的 CPU 自己不會把寫入的順序調過來 */
    l->taken = 0;
}

static volatile uint32_t at_door[MAX_CPUS], stale[MAX_CPUS];   /* 第 n 顆在等大鎖；它的 TLB 要清（拿著大鎖的人設）*/

/* 量：誰拿著多久、別人等他多久。平常不開：每次要多讀兩次 TSC */
static volatile int measuring;
static uint64_t held[LOCK_WHY], waited[LOCK_WHY], since;
static uint32_t why[MAX_CPUS], holder;

static uint64_t tsc(void) {
    uint32_t lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return (uint64_t)hi << 32 | lo;
}

void klock_acquire(void) {
    uint32_t n = cpu_id(), who = holder;
    uint64_t t0 = measuring ? tsc() : 0;
    at_door[n] = 1;
    spin_lock(&kernel_lock);
    at_door[n] = 0;
    if (stale[n]) {
        stale[n] = 0;
        paging_flush();
    }
    if (measuring) {
        since = tsc();
        waited[who] += t0 ? since - t0 : 0;
        holder = why[n];
    }
}

void klock_release(void) {
    if (measuring && since) {
        held[holder] += tsc() - since;
    }
    spin_unlock(&kernel_lock);
}

int klock_mine(void) {
    return kernel_lock.cpu == cpu_id() + 1;
}

void klock_need(void) {
    if (!klock_mine()) {
        klock_acquire();
    }
}

void klock_assert(const char *who) {
    uint32_t flags = irq_save();                     /* 問「第幾顆」與看鎖之間不能被換走 */
    int mine = klock_mine();
    irq_restore(flags);
    if (!mine) {
        vga_write(who);
        lock_panic(": used without the big lock\n");
    }
}

/* klock_stop：在 ring 3 的人中斷一定開著，送一個 VEC_KICK，它就會走到 klock_enter，等我們手上的這一把。
 *  我們放掉之前它進不來，也回不去 ring 3，所以可以放心改它正在用的 page table。不用等它回答：站在門口就是回答。
 *  Step 43：它可能正在 kernel 裡、沒拿大鎖。那時中斷關著，做完、一開中斷就會過來；所以我們手上不能有它可能在等的小鎖 */
void klock_stop(uint32_t n) {
    if (ranks[cpu_id()] != 1u << RANK_KERNEL) {
        lock_panic("klock_stop without the big lock, or with another one\n");
    }
    stale[n] = 1;
    if (!at_door[n]) {
        smp_kick(n);
    }
    while (!at_door[n]) {
        __asm__ volatile ("pause");
    }
}

int klock_at_door(uint32_t n) { return (int)at_door[n]; }

void klock_stop_others(void) {
    for (uint32_t n = 0; n < smp_count(); n++) {
        if (n != cpu_id()) {
            klock_stop(n);
        }
    }
}

/* inside：被打斷的是 ring 0 嗎。ring 0 中斷開著的時候一定拿著大鎖，只有一個例外：在 cpu_idle 裡 hlt 著的 */
static int inside(const struct regs *r) {
    return (r->cs & 3) == 0 && r->eip != (uint32_t)cpu_idle_wake;
}

/* klock_free（Step 43）：從 ring 3 進來、可以不拿大鎖就開始的。走到一半發現不夠，再 klock_need */
static int klock_free(const struct regs *r) {
    return !klock_only && (r->cs & 3) == 3 && (r->int_no == 14 || (r->int_no == 0x80 && syscall_free(r)));
}

void klock_enter(const struct regs *r) {
    if (inside(r)) {
        return;
    }
    if (measuring) why[cpu_id()] = r->int_no == 0x80 ? r->eax & 63 : 64 + (r->int_no & 63);
    if (!klock_free(r)) {
        klock_acquire();
    }
}

void klock_exit(const struct regs *r) {
    if (!inside(r) && klock_mine()) {
        klock_release();
    }
}

void lock_measure(int on) {
    for (int i = 0; on && i < LOCK_WHY; i++) {
        held[i] = waited[i] = 0;
    }
    since = on ? tsc() : 0;
    measuring = on;
}

struct lock_stat lock_measured(uint32_t i) {
    return (struct lock_stat){ (uint32_t)(held[i] >> 10), (uint32_t)(waited[i] >> 10) };
}
