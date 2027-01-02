/* =============================================================================
 * poll.h — 同時等好幾個 fd（Step 55）
 * ========================================================================== */
#ifndef POLL_H
#define POLL_H

#include "types.h"

struct task;
struct pollent;

void poll_changed(void);            /* 有一個 fd 可能變成讀得到、寫得下了。改完、放掉自己的鎖之後才呼叫；中斷裡也可以 */
int  poll_wait(struct task *t, struct pollent *list, uint32_t n, int32_t ms);   /* list 在 kernel 裡。幾個好了；0 = 時間到；-EINTR */

#endif /* POLL_H */
