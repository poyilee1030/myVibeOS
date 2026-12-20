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
#define SYS_OPEN    4     /* open(name)              回傳 fd（Step 19）*/
#define SYS_READ    5     /* read(fd, buf, len)      回傳讀了幾個 byte，檔尾 0（Step 19）*/
#define SYS_CLOSE   6     /* close(fd)               回傳 0（Step 19）*/
#define SYS_SPAWN   7     /* spawn(name)             回傳子行程的 pid（Step 20）*/
#define SYS_WAIT    8     /* wait(pid, &code)        等子行程結束、收結束碼，回傳 0（Step 20）*/
#define SYS_COUNT   9

#define ENOENT      2     /* 沒有這個檔案（Step 19）*/
#define EIO         5     /* 讀磁碟或檔案系統出錯（Step 19）*/
#define ENOEXEC     8     /* 不是能執行的檔案（Step 20）*/
#define EBADF       9     /* 沒有這個 fd */
#define ECHILD      10    /* 不是自己的子行程（Step 20）*/
#define ENOMEM      12    /* kernel 的記憶體不夠（Step 19）*/
#define EFAULT      14    /* 指標指到使用者不能用的記憶體 */
#define EINVAL      22    /* 參數不合理 */
#define EMFILE      24    /* 這個行程的 fd 表滿了（Step 19）*/
#define ENAMETOOLONG 36   /* 檔名太長（Step 19）*/
#define ENOSYS      38    /* 沒有這個 system call */

#define NAME_MAX    12    /* 8.3 檔名最多 12 個字（"ABCDEFGH.TXT"），不含結尾的 0（Step 19）*/

#endif /* SYSCALL_NR_H */
