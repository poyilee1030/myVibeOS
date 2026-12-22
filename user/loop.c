/* =============================================================================
 * loop.c — 停不下來的程式：給 Ctrl+C 與 kill 試（Step 28）
 * =============================================================================
 *  loop          一直轉，不讀鍵盤、不呼叫 kernel
 *  loop orphan   留下一個一直轉的子行程，自己馬上結束：Ctrl+C 碰不到它，要用 kill
 * ========================================================================== */
#include "ulib.h"

int main(int argc, char **argv) {
    (void)argv;
    if (argc > 1) {
        int pid = fork();
        if (pid != 0) {
            puts("loop: left pid ");
            putd(pid);
            puts(" running\n");
            return pid < 0;
        }
    } else {
        puts("loop: running, press Ctrl+C\n");
    }
    for (;;) {
    }
}
