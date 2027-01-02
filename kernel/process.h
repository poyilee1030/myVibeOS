/* =============================================================================
 * process.h — 從檔案系統執行使用者程式（Step 15 起；Step 17 改成載入 ELF、各自的位址空間）
 * =============================================================================
 *  一個行程 = 一份 page directory（使用者區私有、kernel 區共用）+ 一個 joinable 的 task。
 *    process_spawn  找檔案 → 建 page directory → elf_load → 建 task（還沒等它）
 *    process_wait   等它結束、收結束碼 → 回收 task → vm_destroy 還掉所有頁
 *  兩份可以同時存在：spawn 兩次，再各自 wait。
 * ========================================================================== */
#ifndef PROCESS_H
#define PROCESS_H

#include "types.h"
#include "lock.h"
#include "elf.h"
#include "syscall_nr.h"
#include "task.h"
#include "vm.h"

struct file;

/* 行程是「擁有東西的人」，task 是「在跑的人」（Step 49 分開；之前全部放在 PCB 裡）。
 *  kernel thread 也有一個：沒有位址空間，但一樣有 fd 表與目前目錄 */
struct process {
    uint32_t pid;                 /* = 它的第一個 task 的號碼；0 = 還沒開始跑 */
    struct vm *vm;                /* 位址空間（Step 34）；kernel thread 是 0。行程結束之後還留著，process_wait 才拆 */
    struct spinlock files_lock;   /* 查一格、多算一個人，要一次做完：讀寫 pipe 的不拿大鎖，別條可能正在關它（Step 50）*/
    struct file *files[TASK_MAX_FILES];   /* fd 表（Step 19）：files[fd]，0 = 沒開；0–2 一開始是主控台（Step 27）*/
    uint16_t cwd;                 /* 目前的目錄：它的第一個 cluster，0 = 根目錄（Step 38）。fork、spawn 時照抄 */
    uint32_t pgid;                /* 哪一個 process group；= 這一組第一個的 pid；只有 pid 0 是 0（Step 28）*/
    uint32_t pending;             /* 收到還沒處理的 signal：第 n 個位元 = 第 n 號 */
    uint32_t handler[NSIG];       /* 每個 signal 怎麼辦：SIG_DFL、SIG_IGN 或使用者的函式 */
    uint32_t restorer;            /* 處理函式的返回位址（ulib.h 的 sig_return）*/
    int32_t  exit_code;
    uint32_t threads;             /* 還沒結束的 task 有幾個；0 = 整個行程結束了 */
    uint32_t refs;                /* 誰還指著這一份：它的每一個 PCB（含 zombie），與行程表的那一格 */
    struct wait_queue exited;     /* 等它結束的人（process_wait）*/
    uint32_t parent;              /* 父行程的 pid（Step 20）：只有它能 wait；它先結束就改成 0 */
    int      orphan;              /* 1 = 父行程先走了，由 pid 0 的 process_reap_orphans 收 */
    int      ending;              /* 1 = 除了 stays，其他的都要結束：走到回 ring 3 的門口就自己走出去（Step 49）*/
    struct task *stays;           /* exec 的那一條；0 = 一條都不留（exit、出錯、signal）*/
};

static inline struct vm *task_vm(const struct task *t) { return t->proc->vm; }
static inline uint32_t   task_pd(const struct task *t) { return t->proc->vm ? t->proc->vm->pd : 0; }   /* 跑它的時候 CR3 要是哪一份；0 = kernel 的 */

#define THREAD_MAX 16                 /* 一個行程最多幾條，含結束了還沒有人 join 的 */

static inline int must_leave(const struct task *t) { return t->proc->ending && t->proc->stays != t; }

struct process *process_new(struct vm *vm);                     /* 一個還沒有 task 的行程：組、目錄和目前這個一樣，其他是空的。refs = 0；heap 不夠回 0 */
void process_put(struct process *p);                            /* 少一個人指著它；最後一個走了就還掉（vm 不在這裡拆）*/
struct process *process_at(uint32_t i);                         /* 行程表的第 i 格：使用者行程，含結束了還沒被 wait 的；空的是 0 */
#define MAX_PROCS 24                  /* Step 55 之前是 8：桌面、每個視窗一個程式、終端機裡的 shell 與它的管線 */

/* Step 38 起就是 errno，打不開檔案的原因（-ENOTDIR、-EISDIR、-EIO……）也原樣往上傳 */
#define PROC_NOT_FOUND  (-ENOENT)     /* 檔案系統裡沒有這個檔案 */
#define PROC_BAD_ELF    (-ENOEXEC)    /* 不是能執行的 ELF（elf_load 已經印出原因）*/
#define PROC_NO_MEMORY  (-ENOMEM)     /* 頁框、heap 或行程表不夠 */

/* Step 20：每個行程記下父行程（spawn 它的那個 task 的 pid）。只有父行程能 wait 它；
 * 父行程先結束的話，子行程交給 pid 0（process_exited），由 pid 0 來收。 */
/* args（Step 24）：交給 main 的 argc、argv；0 或一個都沒有 = 只有 argv[0] = name */
int process_spawn(const char *name, const struct exec_args *args, uint32_t *pid);   /* 0 或上面的負數 */
int args_add(struct exec_args *a, const char *s);               /* 在 a 後面加一個參數；放不下回 -1 */
int process_wait(uint32_t pid, int32_t *code);                  /* 0；不是呼叫者的子行程（或沒有這個行程）-1；收到 signal -EINTR */
struct regs;
int32_t process_fork(const struct regs *r);                     /* Step 26：回子行程的 pid，或 -errno */
int process_exec(const char *name, const struct exec_args *args, struct regs *r);   /* Step 26：0（r 已經改成新程式的起點）或 PROC_…；失敗時什麼都沒改 */
void process_exited(uint32_t pid);                              /* pid 結束了：它的子行程變成孤兒、交給 pid 0（task.c 呼叫）*/
void process_reap_orphans(void);                                /* pid 0 呼叫：已經結束的孤兒，wait 它、還它的頁 */
int  process_is_child(uint32_t pid);                            /* 是不是目前這個行程的子行程（Step 28）*/
int  process_exists(uint32_t pid);                              /* 行程表裡還有這個 pid（還沒被回收）*/
int process_run(const char *name, const struct exec_args *args, uint32_t *pid, int32_t *code); /* spawn + wait */
void process_set_verbose(int on);                               /* 載入成功時印不印「elf: …」：只有開機測試印（Step 24）*/

#endif /* PROCESS_H */
