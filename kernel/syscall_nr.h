/* =============================================================================
 * syscall_nr.h — system call 的號碼與錯誤碼（Step 15）
 * =============================================================================
 *  kernel（kernel/syscall.c）與使用者程式（user/ulib.h）共用這一份：號碼一邊改、另一邊沒改，
 *  使用者呼叫 write 卻跑到 exit，這種錯誤很難查。所以只寫數字，不放任何 kernel 的型別，
 *  使用者程式編譯時用 -Ikernel 拿到它。
 *
 *  呼叫慣例（照 Linux i386 的 int 0x80）：eax = 號碼，ebx、ecx、edx = 第 1、2、3 個參數；
 *  回傳值放在 eax，負數表示錯誤（-errno）。
 * ========================================================================== */
#ifndef SYSCALL_NR_H
#define SYSCALL_NR_H

#define SYS_EXIT    0     /* exit(code)              不返回 */
#define SYS_WRITE   1     /* write(fd, buf, len)     回傳寫了幾個 byte */
#define SYS_GETPID  2     /* getpid()                回傳自己的 pid */
#define SYS_YIELD   3     /* yield()                 讓出 CPU，回傳 0 */
#define SYS_COUNT   4

#define EBADF       9     /* 沒有這個 fd */
#define EFAULT      14    /* 指標指到使用者不能用的記憶體 */
#define EINVAL      22    /* 參數不合理 */
#define ENOSYS      38    /* 沒有這個 system call */

#endif /* SYSCALL_NR_H */
