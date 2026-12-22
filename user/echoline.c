/* =============================================================================
 * echoline.c — read(0, …)：從鍵盤讀一行（Step 20）
 * =============================================================================
 *  read(0, buf, n) 在沒有按鍵時會等（kernel 讓 CPU 去 hlt），有按鍵就回傳現有的字元，
 *  不一定湊滿 n 個。所以這裡一次要 16 個、拿到幾個算幾個，邊拿邊印（kernel 不會替我們回顯）。
 *  Enter（'\n'）結束，結束碼是這一行的字數。
 * ========================================================================== */
#include "ulib.h"

int main(void) {
    char line[33];
    int len = 0;
    puts("echoline: type a line and press Enter\n");
    for (;;) {
        char buf[16];
        int n = read(0, buf, sizeof buf);
        if (n <= 0) {                         /* 0：標準輸入接在 pipe 上、寫端都關了（Step 27）*/
            return n;
        }
        for (int i = 0; i < n; i++) {
            write(1, &buf[i], 1);             /* 回顯 */
            if (buf[i] == '\n') {
                line[len] = 0;
                puts("echoline: read \"");
                puts(line);
                puts("\" (");
                putd(len);
                puts(" chars)\n");
                return len;
            }
            if (len < (int)sizeof line - 1 && buf[i] >= ' ') {
                line[len++] = buf[i];
            }
        }
    }
}
