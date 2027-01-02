/* =============================================================================
 * signal.h — signal 與 process group（Step 28）
 * =============================================================================
 *  送（signal_send）只在行程那裡記一個位元、必要時把睡著的叫醒；
 *  收（signal_deliver）在那個行程要回 ring 3 的門口才做：結束它，或讓它先去跑自己的處理函式。
 * ========================================================================== */
#ifndef SIGNAL_H
#define SIGNAL_H

#include "types.h"

struct process;
struct task;
struct regs;

int  signal_pending(const struct task *t);             /* 有沒有現在就該處理的 signal：睡著的人醒來先看這個 */
void signal_send(struct process *p, int sig);          /* 記下來、叫醒；中斷 handler 裡也能用 */
void signal_pass(const struct task *leaving);      /* 一條執行緒要結束了、行程還在：收到還沒處理的，叫別條去處理（Step 49）*/
void signal_group(uint32_t pgid, int sig);             /* 送給一整組；0 = 沒有這一組，不做事。中斷裡也能用 */
void signal_deliver(struct regs *r);                   /* 三個中斷入口的最後呼叫；r 不是要回 ring 3 就什麼都不做 */
void signal_exec(struct task *t);                      /* exec：處理函式的位址在新程式裡沒有意義，改回預設 */

/* system call 的實作；回 0 以上或 -errno */
int32_t signal_kill(uint32_t pid, int sig);
int32_t signal_set(int sig, uint32_t handler, uint32_t restorer);
int32_t signal_return(struct regs *r);
int32_t signal_setpgid(uint32_t pid, uint32_t pgid);
struct tty;
int32_t signal_tcsetpgrp(struct tty *tty, uint32_t pgid);

#endif /* SIGNAL_H */
