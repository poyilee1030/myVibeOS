/* =============================================================================
 * calls.c — 一直進 kernel（Step 41）
 * =============================================================================
 *  每一顆 CPU 上跑一份，同時一直呼叫 getpid、sbrk、mmap、munmap、write。每一輪要一頁、碰它（#PF 才配頁框）、
 *  要看到全 0、寫進自己的 pid、再還掉。kernel 的資料被兩顆同時改壞的話，這裡會看到別人的頁、錯的 break，
 *  或頁框漏掉（開機測試最後會比）。
 *  整行只有一個字母的那幾行一次 write 印完：中間不能混進別人的字（scripts/smp-check.py 會看）。
 * ========================================================================== */
#include "ulib.h"

#define ROUNDS 2000

int main(void) {
    int me = getpid(), base = sbrk(0), wrong = 0;
    char line[61];
    for (int i = 0; i < 60; i++) line[i] = (char)('A' + me % 26);
    line[60] = '\n';
    for (int i = 0; i < ROUNDS; i++) {
        wrong += getpid() != me;
        wrong += sbrk(16) != base + 16 * i;
        int *p = (int *)mmap(-1, 4096, 0);
        if ((int)p < 0) return 2;
        for (int k = 0; k < 1024; k += 93) wrong += p[k] != 0;
        for (int k = 0; k < 1024; k += 93) p[k] = me;
        wrong += getpid() != me;
        for (int k = 0; k < 1024; k += 93) wrong += p[k] != me;
        wrong += munmap((int)p) != 0;
        if (i % 400 == 0) wrong += write(1, line, sizeof line) != sizeof line;
    }
    return wrong != 0;
}
