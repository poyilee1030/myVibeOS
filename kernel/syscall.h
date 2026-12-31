/* =============================================================================
 * syscall.h — int 0x80 的 system call 介面（Step 15）
 * ========================================================================== */
#ifndef SYSCALL_H
#define SYSCALL_H

#include "types.h"
#include "syscall_nr.h"

#define SYSCALL_VECTOR 0x80

struct regs;
int  syscall_free(const struct regs *r);   /* 不拿大鎖就可以開始做的（Step 43，lock.c 問）*/
void syscall_init(void);       /* IDT 的 0x80 號門：DPL 3 的 interrupt gate，指向 isr_stubs.S 的 syscall_stub */

#endif /* SYSCALL_H */
