/* =============================================================================
 * vm.c — 用到才配頁的測試：heap、堆疊、fork（Step 34）
 * =============================================================================
 *  看兩個數字（sysinfo）：空頁框，和「答應了還沒配」的頁數。sbrk 只動後面那個；
 *  第一次碰到某一頁時，前面的少一、後面的也少一。
 *  會出事的都放在子行程裡做：被 kernel 結束的是它，父行程收到 -1。結束碼 0 = 全部和預期一樣。
 * ========================================================================== */
#include "ulib.h"

#define PAGE 4096
#define BIG  (7 << 19)                       /* 3.5 MB = 896 頁 */

static struct sysinfo was, now;
static int ok = 1;

static void check(int good) { ok &= good; }

static void mark(void) { sysinfo(&was); }
static int taken(void) { sysinfo(&now); return (int)(was.free_frames - now.free_frames); }   /* 從 mark 起配了幾頁 */
static int more_promised(void) { return (int)(now.promised - was.promised); }               /* 先呼叫 taken */

static int zeros(const char *p, int n) {
    for (int i = 0; i < n; i++) if (p[i]) return 0;
    return 1;
}

/* 每一層用掉一千多 bytes 的堆疊；volatile：編譯器不能把它省掉，也不能改成迴圈 */
static int __attribute__((noinline)) deep(int levels) {
    volatile char pad[1000];
    pad[0] = 1;
    pad[999] = 1;
    return levels > 1 ? deep(levels - 1) + pad[0] : pad[999];
}

/* 一次就要一大塊：esp 一口氣往下跳，先碰到的是陣列最低的那一個 byte */
static int __attribute__((noinline)) big9000(void) {
    volatile char a[9000];
    a[0] = 'S';
    a[8999] = 'S';
    return a[0] == 'S' && a[8999] == 'S';
}

static int __attribute__((noinline)) huge(int again) {
    volatile char a[40000];
    a[0] = 'S';
    return again ? huge(0) + a[0] : a[0];
}

static int code_of(int pid) {
    int code = -99;
    wait(pid, &code);
    return code;
}

int main(void) {
    touch_all();                             /* Step 35：量的時候自己不會多用一頁 */
    mark();
    char *p = (char *)sbrk(BIG);
    int t = taken(), m = more_promised();
    puts("vm: sbrk(3.5 MB): "); putd(t); puts(" frames taken, "); putd(m); puts(" pages promised\n");
    check((int)p > 0 && t == 0 && m == BIG / PAGE);
    if ((int)p <= 0) return 1;

    mark();
    p[0] = p[100 * PAGE] = p[800 * PAGE + 5] = 'x';
    t = taken(); m = more_promised();
    puts("vm: wrote to 3 of them: "); putd(t); puts(" frames taken, "); putd(-m); puts(" fewer promised\n");
    check(t == 3 && m == -3);

    mark();
    int z = zeros(p + 200 * PAGE, 10 * PAGE) && zeros(p + 1, PAGE - 1) && p[0] == 'x';
    t = taken();
    puts("vm: read 10 pages never written: "); puts(z ? "all 0, " : "NOT 0, "); putd(t); puts(" frames taken\n");
    check(z && t == 10);

    int fd = open("/notes.txt");
    mark();
    int r = read(fd, p + 300 * PAGE - 4, 10);   /* 跨兩頁，兩頁都還沒碰過：要 kernel 自己先配好 */
    t = taken();
    puts("vm: read() into 2 pages never touched = "); putd(r); puts(": \"");
    write(1, p + 300 * PAGE - 4, 10); puts("\", "); putd(t); puts(" frames taken\n");
    check(r == 10 && t == 2);
    int e = read(fd, p + BIG - 4, 10);          /* 後半段超過 break */
    puts("vm: read() across the break = "); putd(e); puts("\n");
    check(e == -EFAULT);
    close(fd);
    struct sysinfo *fresh = (struct sysinfo *)(p + 700 * PAGE);   /* 放答案的那一頁現在才配：數字要連它一起算 */
    sysinfo(fresh);
    sysinfo(&now);
    int same = fresh->free_frames == now.free_frames && fresh->promised == now.promised;
    puts("vm: sysinfo() into a page never touched: the numbers "); puts(same ? "include that page\n" : "are ONE PAGE OLD\n");
    check(same);

    mark();
    int d = deep(40);
    t = taken();
    puts("vm: 40 calls deep, 1000 bytes each: "); puts(d == 40 && t >= 9 && t <= 11 ? "the stack grew\n" : "WRONG\n");
    check(d == 40 && t >= 9 && t <= 11);

    /* fork：沒碰過的頁，子行程碰了是子行程的 */
    mark();
    int pid = fork();
    if (pid == 0) {
        p[500 * PAGE] = 'c';
        p[0] = 'c';
        return zeros(p + 501 * PAGE, PAGE) && p[100 * PAGE] == 'x' ? 7 : 8;
    }
    int c = code_of(pid);
    t = taken(); m = more_promised();
    puts("vm: a child wrote to 2 pages, exit code "); putd(c);
    puts(p[0] == 'x' && p[500 * PAGE] == 0 ? "; not seen here" : "; SEEN HERE"); puts(t == 0 && m == 0 ? ", all given back\n" : ", NOT given back\n");
    check(c == 7 && p[0] == 'x' && p[500 * PAGE] == 0 && t == 0 && m == 0);

    /* heap 長到不能再長：最後幾頁寫滿，堆疊上放大陣列，heap 不能被蓋到 */
    while (sbrk(PAGE) > 0) { }
    char *top = (char *)sbrk(0) - 4 * PAGE;
    for (int i = 0; i < 4 * PAGE; i++) top[i] = 'h';
    int b = big9000();
    same = 1;
    for (int i = 0; i < 4 * PAGE; i++) same &= top[i] == 'h';
    puts("vm: a 9000-byte array on the stack, the heap as big as it gets: "); puts(b && same ? "both intact\n" : "the heap was OVERWRITTEN\n");
    check(b && same);

    if ((pid = fork()) == 0) return huge(1) != 0;                /* 80000 bytes：超過 64 KB，落在堆疊與 heap 之間的空隙 */
    c = code_of(pid);
    puts("vm: 80000 bytes of arrays: exit code "); putd(c); puts("\n");
    check(c == -1);
    if ((pid = fork()) == 0) return deep(1 << 20) != 0;          /* 等於沒有終點 */
    c = code_of(pid);
    puts("vm: recursion that never ends: exit code "); putd(c); puts("\n");
    check(c == -1);
    if ((pid = fork()) == 0) return *(volatile char *)(top + 5 * PAGE);   /* break 之後：沒有人答應過 */
    c = code_of(pid);
    puts("vm: a wild pointer past the break: exit code "); putd(c); puts("\n");
    check(c == -1);
    return ok ? 0 : 1;
}
