/* =============================================================================
 * hello.c — 第一個用 C 寫的使用者程式（Step 15）
 * =============================================================================
 *  在 ring 3 執行，所有輸出都經過 write 這個 system call。順便試試 kernel 會不會擋下
 *  壞的參數：kernel 的位址、沒映射的位址、不存在的號碼、不存在的 fd。
 * ========================================================================== */
#include "ulib.h"

int main(void) {
    puts("hello from ring 3\n");
    puts("my pid is ");
    putd(getpid());
    puts("\n");

    puts("write(1, kernel address, 4) = ");
    putd(write(1, (const char *)0x00100000, 4));      /* kernel 的 page directory */
    puts("\n");
    puts("write(1, unmapped address, 4) = ");
    putd(write(1, (const char *)0x40300000, 4));      /* 使用者區裡、但沒映射 */
    puts("\n");
    puts("syscall 99 = ");
    putd(syscall3(99, 0, 0, 0));
    puts("\n");
    puts("write(5, \"x\", 1) = ");
    putd(write(5, "x", 1));                           /* fd 5 沒開（Step 19 起 0、1、2 都是主控台）*/
    puts("\n");

    yield();
    return 7;
}
