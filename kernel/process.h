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
#include "elf.h"
#include "syscall_nr.h"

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
