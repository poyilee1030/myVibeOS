/* futex.h — 「那一格還是這個值，就讓我睡」（Step 51）。規則見 futex.c */
#ifndef FUTEX_H
#define FUTEX_H

#include "types.h"

int32_t futex_wait(uint32_t addr, uint32_t val);   /* *addr 還是 val 才睡，被叫醒回 0；已經不是了 -EAGAIN；signal -EINTR；位址不對 -EFAULT、-EINVAL */
int32_t futex_wake(uint32_t addr, uint32_t n);     /* 叫醒最多 n 個睡在 addr 上的；回傳叫醒了幾個 */

#endif /* FUTEX_H */
