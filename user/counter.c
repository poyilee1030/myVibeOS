/* counter.c — 同時跑兩份，證明每個程式有自己的位址空間（Step 17）
 *  value 在 .data 的第一個位置（0x40001000），兩份程式看到的是同一個虛擬位址。
 *  各自把自己的 pid 寫進去、讓出三次（讓另一份也寫一次），再把 value 當結束碼回傳：
 *  位址空間分開的話，回傳的是自己的 pid；共用的話，兩份都回傳後寫的那一份的 pid。
 *  zeros 在 .bss：ELF 裡不佔空間，loader 要清成 0。 */
#include "ulib.h"

int value = -1;                 /* .data：檔案裡有初值 */
int zeros[512];                 /* .bss：2 KB，檔案裡沒有（不加 static：不然 gcc 知道沒人寫它，整個檢查會被最佳化掉）*/

/* 一整行用一次 write 印出去：一個 system call 執行時中斷是關著的，兩份程式的字不會攪在一起 */
static int add_str(char *b, int n, const char *s) {
    while (*s) b[n++] = *s++;
    return n;
}

static int add_hex(char *b, int n, unsigned v) {
    n = add_str(b, n, "0x");
    for (int i = 28; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(v >> i) & 0xF];
    return n;
}

int main(void) {
    for (int i = 0; i < 512; i++) {
        if (zeros[i]) {
            puts("counter: .bss is not zero\n");
            return -2;
        }
    }
    value = getpid();
    char line[64];
    int n = add_str(line, 0, "counter: value is at ");
    n = add_hex(line, n, (unsigned)&value);
    line[n++] = '\n';
    write(1, line, n);
    for (int i = 0; i < 3; i++) {
        yield();
    }
    return value;
}
