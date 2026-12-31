/* =============================================================================
 * task.h — 多工：task（PCB）、context switch、round-robin 排程（Step 13）
 * =============================================================================
 *  task = 一條可以被暫停、之後從停下的地方接著跑的執行流。Step 13 的 task 都是 kernel thread：
 *  全部共用 kernel 的位址空間，各自有一塊 kernel 堆疊。Step 17 起 task 可以帶自己的 page directory
 *  （cr3），schedule 換 task 時一起換 CR3。
 *
 *  換 task 的時機只有兩個：
 *    task_yield()  自願讓出（合作式）
 *    IRQ0          時間片用完，irq_handler 送完 EOI 之後呼叫 schedule()（搶佔式）
 * ========================================================================== */
#ifndef TASK_H
#define TASK_H

#include "types.h"
#include "wait.h"

#define TASK_STACK_SIZE 4096u   /* 每個 task 的 kernel 堆疊（從 heap 拿）*/
#define TASK_SLICE      5u      /* 時間片：幾個 PIT tick（PIT_HZ = 100 → 50 ms）*/
#define TASK_MAX_NAME   12
#define TASK_MAX_FILES  8       /* 每個行程的 fd 表：0–7，0、1、2 是主控台（Step 19）*/

#define NSIG            16      /* signal 的號碼小於它（Step 28）*/

struct file;

struct vm;

/* 一個使用者程式開始跑之前就要在 PCB 裡的東西（Step 24）；kernel thread 沒有這一份 */
struct user_image {
    struct vm *vm;                /* 位址空間（Step 34 起；之前這裡是 page directory 與 break）*/
    uint32_t eip, esp;
};

enum task_state {
    TASK_RUNNING,   /* 正在 CPU 上跑（每顆 CPU 一個）*/
    TASK_READY,     /* 可以跑，排隊等輪到它 */
    TASK_BLOCKED,   /* 睡在一條 wait queue 上，等別人叫醒：排程跳過它（Step 25）*/
    TASK_ZOMBIE,    /* 結束了，等別的 task 回收它的堆疊與 PCB */
};

/* PCB（Process Control Block）。esp 必須是第一個欄位：switch.S 用 (%eax) 直接存取它。 */
struct task {
    uint32_t esp;                 /* 被換下來時的堆疊指標：callee-saved 暫存器與返回位址都存在那裡 */
    uint32_t pid;
    enum task_state state;
    char name[TASK_MAX_NAME];
    void (*entry)(void);          /* 第一次被換進來時要呼叫的函式 */
    uint8_t *stack;               /* kmalloc 來的堆疊底（pid 0 用開機堆疊，這裡是 0）*/
    uint32_t kstack_top;          /* kernel 堆疊頂：換到這個 task 時寫進 TSS 的 esp0（Step 14）*/
    uint32_t cpu;                 /* 在第幾顆 CPU 上跑；沒在跑的，是上一次在哪一顆（Step 42）*/
    uint32_t runs;                /* 被換進來幾次（觀察用）*/
    int32_t  exit_code;           /* 結束碼：exit(code) 或被殺時的 -1（Step 15）*/
    int      joinable;            /* 1 = 有人會 task_wait 它：變成 zombie 之後先留著，等結束碼被收走才回收 */
    uint32_t cr3;                 /* 這個 task 的 page directory（實體位址）；0 = kernel 那一份（Step 17）*/
    struct vm *vm;                /* 位址空間：答應過哪些位址、break 在哪裡（Step 34）；cr3 就是 vm->pd，kernel thread 是 0 */
    uint32_t user_eip;            /* 使用者程式的進入點（Step 17）*/
    uint32_t user_esp;            /* 進入時的使用者 esp：argc、argv 已經排在那裡（Step 24）*/
    struct wait_queue *waiting_on;  /* 睡在哪一條 wait queue 上；0 = 沒在睡（Step 25）*/
    struct task *wait_next;       /* 同一條 wait queue 上的下一個 */
    int      has_deadline;        /* 睡著、而且最多睡到 wake_at 這個 tick（sleep_on_until；Step 31）*/
    uint32_t wake_at;
    int      timed_out;           /* 是時間到才醒的，不是被叫醒的 */
    struct wait_queue exited;     /* 等這個 task 結束的人睡在這裡 */
    int      interruptible;       /* 睡著時收到 signal 可以叫醒它（sleep_on_intr；Step 28）*/
    uint32_t pgid;                /* 哪一個 process group；= 這一組第一個的 pid；只有 pid 0 是 0 */
    uint32_t pending, blocked;    /* 收到還沒處理的、暫時不處理的 signal：第 n 個位元 = 第 n 號 */
    uint32_t handler[NSIG];       /* 每個 signal 怎麼辦：SIG_DFL、SIG_IGN 或使用者的函式 */
    uint32_t restorer;            /* 處理函式的返回位址（ulib.h 的 sig_return）*/
    struct file *files[TASK_MAX_FILES];   /* fd 表（Step 19）：files[fd]，0 = 沒開；0–2 一開始是主控台（Step 27）*/
    uint16_t cwd;                 /* 目前的目錄：它的第一個 cluster，0 = 根目錄（Step 38）。fork、spawn 時照抄 */
    struct task *next;            /* 所有 task 串成一個環：round-robin 就是沿著環走 */
};

void task_init(void);                                  /* 目前的執行流（kernel_main）登記成 pid 0 */
struct task *task_create(const char *name, void (*fn)(void));   /* 建一個 READY 的 task；heap 不夠回 0 */
/* task_spawn：同上，joinable = 1 時在 task 上環「之前」就標好（不然它可能在你標之前就跑完、被回收）。
 * joinable 的 task 一定要有人 task_wait：結束碼沒被收走之前，它的 PCB 與堆疊不會被回收。 */
struct task *task_spawn(const char *name, void (*fn)(void), int joinable);
/* task_spawn_in：同上，再指定使用者程式的位址空間與起點（Step 17）。u = 0：kernel thread，用 kernel 那一份。
 * 也是上環「之前」就填好：上環之後隨時可能被換進去，那時 user_eip、user_esp 都要已經在了。 */
struct task *task_spawn_in(const char *name, void (*fn)(void), int joinable, const struct user_image *u);
/* task_fork（Step 26）：目前這個行程的複本。r 是它 system call 的現場：子行程從同一條指令接著跑，只有 eax = 0。
 *  u 是子行程的位址空間；fd 表共用開檔物件。heap 不夠回 0。 */
struct regs;
struct task *task_fork(const struct regs *r, const struct user_image *u);
void task_exec(const char *name, const struct user_image *u);   /* exec：目前的 task 換上新的名字與位址空間，並切過去（Step 26）*/
void task_yield(void);                                 /* 讓給下一個 READY 的 task（沒有別人就直接回來）*/
void task_exit(void) __attribute__((noreturn));        /* 結束自己：變成 zombie、換走，永遠不回來 */
void task_exit_with(int32_t code) __attribute__((noreturn));   /* 同上，帶結束碼（Step 15）*/
int  task_wait(uint32_t pid, int32_t *code);          /* 睡著等 joinable 的 task 結束、收走結束碼；0 = 成功，-1 = 沒有這個 pid，-EINTR = 收到 signal */
int  task_kill(uint32_t pid);                          /* 把別的 task 變成 zombie；0 = 成功，-1 = 沒有這個 pid 或不能殺 */
int  task_sleep(uint32_t ticks);                       /* 睡到至少 ticks 個 tick 之後（Step 25）；0，或被 signal 打斷 -EINTR */
void task_cpu_loop(uint32_t kstack_top) __attribute__((noreturn));   /* 其他 CPU 的 idle：拿著大鎖、關著中斷進來（Step 41）*/
void task_stop(const struct vm *vm);                   /* 用 vm 的行程正在別顆上跑的話，停住它，直到這一顆放掉大鎖（Step 42）；0 = 搬完了 */
void task_idle(void);                                  /* 只給 pid 0 與各顆的 idle（中斷要關著）：有別人可跑就讓出，沒有就 hlt 到下一個中斷 */
void task_ready(struct task *t);                       /* BLOCKED → READY，並找一顆 CPU 來跑它（wait.c、signal.c 用，要拿著 sched_lock）*/
struct task *task_current(void);
int  task_in_dir(uint16_t dir);                         /* 有沒有還活著的 task 的目前目錄是它（Step 38）*/
int  task_alive(uint32_t pid);                         /* 這個 pid 還在、而且不是 zombie */
uint32_t task_count(void);                             /* 環上有幾個 task（含還沒回收的 zombie）*/
uint32_t task_switches(void);                          /* 開機以來 context switch 的次數 */
const char *task_state_name(enum task_state s);
/* 給 ps：關著中斷把環上每個 task 的 pid、狀態、名字抄一份（最多 max 個），回傳抄了幾個。
 * 不能邊走環邊印：印字時中斷開著，IRQ0 可能在中途 reap 掉下一個 PCB。 */
struct task_info {
    uint32_t pid;
    enum task_state state;
    uint32_t cpu;
    char name[TASK_MAX_NAME];
};
uint32_t task_snapshot(struct task_info *out, uint32_t max);

/* 給 PIT 與 irq.c 用 */
void sched_tick(void);                                 /* IRQ0 每 tick 呼叫：叫醒睡到時間的、扣時間片，用完就設「需要重排」*/
void sched_slice(void);                                /* 每一顆自己的 tick：只扣自己的時間片（Step 42）*/
void sched_kicked(void);                               /* 這一顆收到 VEC_KICK：只記次數 */
int  task_cpu_halted(uint32_t n);                      /* 第 n 顆現在沒事做（拿著大鎖問）*/
uint32_t task_cpu_kicks(uint32_t n);                   /* 第 n 顆收到幾次 */
uint32_t task_cpu_ticks(uint32_t n);                   /* 第 n 顆自己的時鐘走了幾步 */
int  sched_need_resched(void);
/* Step 43：環、狀態與 wait queue 的鎖。中斷要關著 */
void sched_lock(void);
void sched_unlock(void);
void task_reap(void);                                  /* 收掉結束了、沒有人要等的；沒拿著大鎖就不做事 */
void sched_switch(void);                               /* 拿著 sched_lock 進來：換下一個人跑；回來時已經放掉 */
void schedule(void);                                   /* 選下一個 READY 的 task 並換過去（呼叫時中斷要關著）*/

#endif /* TASK_H */
