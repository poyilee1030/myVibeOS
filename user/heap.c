/* =============================================================================
 * heap.c — 使用者 heap 的測試：malloc、free、sbrk（Step 24）
 * =============================================================================
 *  位置都印成「離第一個 break 幾 bytes」：程式本身佔幾頁依工具鏈而不同，heap 的起點也跟著不同。
 *  最後要一塊 3.5 MB（896 頁，比 1–4 MB 之間的 768 個頁框多），看是不是全 0、寫滿，
 *  再 spawn 別的程式：page table 要的低處頁框還在，才啟動得起來。
 * ========================================================================== */
#include "ulib.h"

static int base;                               /* 第一次 malloc 之前的 break */
static int failed;

static void at(const void *p) {                /* 印「+位移」；沒配到印 0 */
    if (p) puts("+");
    putd(p ? (int)p - base : 0);
}

static void fill(char *p, int n, char v)            { for (int i = 0; i < n; i++) p[i] = v; }
static int  same(const char *p, int n, char v)      { for (int i = 0; i < n; i++) if (p[i] != v) return 0; return 1; }
static void check(int ok, const char *yes)          { puts(ok ? yes : "WRONG\n"); failed |= !ok; }

int main(void) {
    base = sbrk(0);
    char *a = malloc(10), *b = malloc(100), *c = malloc(32);
    puts("heap: malloc 10, 100, 32 -> "); at(a); puts(" "); at(b); puts(" "); at(c); puts("\n");
    if (!a || !b || !c) return 1;
    fill(a, 10, 'a'); fill(b, 100, 'b'); fill(c, 32, 'c');
    puts("heap: ");
    check(same(a, 10, 'a') && same(b, 100, 'b') && same(c, 32, 'c'), "filled and checked 3 blocks\n");

    free(b);
    char *d = malloc(50);
    puts("heap: free the middle one, malloc 50 -> "); at(d); check(d == b, " (reused)\n");
    free((void *)0x40000000);                  /* 程式的第一個 byte：往前 16 bytes 已經不是使用者區 */
    free(c); free(c);
    puts("heap: free the start of the program, free a block twice: both ignored\n");
    free(a); free(d);
    char *e = malloc(3000);
    puts("heap: free all, malloc 3000 -> "); at(e); check(e == a, " (coalesced)\n");
    char *f = malloc(10000);
    puts("heap: malloc 10000 -> "); at(f); puts(", the break is now +"); putd(sbrk(0) - base); puts("\n");
    if (!e || !f) return 1;
    fill(f, 10000, 'f');
    puts("heap: malloc 8 MB -> "); at(malloc(8 << 20)); puts("\n");

    int gap = sbrk(5);                         /* 程式自己動了 break：這 5 bytes 不是 malloc 的 */
    fill((char *)gap, 5, 'g');
    char *g = malloc(5000), *h = malloc(4000);
    puts("heap: ");
    if (g && h) { fill(g, 5000, 'x'); fill(h, 4000, 'y'); }
    check(g && h && g >= (char *)gap + 5 && ((int)g & 15) == 0 && same((char *)gap, 5, 'g') &&
          same(g, 5000, 'x') && same(f, 10000, 'f'), "the program calls sbrk(5) itself, malloc still works\n");
    free(g); free(h); free(f); free(e);

    int now = sbrk(0), neg = sbrk(-4096), over = sbrk(4 << 20);
    puts("heap: sbrk(-4096) = "); putd(neg); puts(", sbrk(4 MB) = "); putd(over);
    check(sbrk(0) == now, ", break unchanged\n");

    int n = 7 << 19;                           /* 3.5 MB */
    char *big = (char *)sbrk(n);
    puts("heap: sbrk(3.5 MB)");
    if ((int)big < 0) { puts(" = "); putd((int)big); puts("\n"); return 1; }
    check(same(big, n, 0), ": every new byte is 0\n");
    fill(big, n, (char)0xA5);                  /* 弄髒：下一次跑、拿到同一批頁框的程式要看到 0 */

    int code = -100, pid = spawn("/COUNTER.ELF");
    if (pid > 0) wait(pid, &code);
    puts("heap: spawn(\"COUNTER.ELF\") now = "); putd(pid); puts(", exit code "); putd(code); puts("\n");
    return failed || pid < 0 || code != pid;
}
