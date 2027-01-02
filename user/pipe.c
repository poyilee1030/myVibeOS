/* =============================================================================
 * pipe.c — pipe 與 dup2 的測試（Step 27）
 * =============================================================================
 *  前半在同一個行程裡試規則（檔尾、沒有人讀、方向錯），後半用 fork 讓兩個行程各拿一端：
 *  資料比緩衝區大，兩邊都會睡、都要被叫醒。結束碼 0 = 全部和預期一樣。
 * ========================================================================== */
#include "ulib.h"

#define BIG 1600                            /* 三倍多的緩衝區（512）*/

static char big[BIG], got[BIG];
static int ok = 1;

static void check(int good) { ok &= good; }

int main(void) {
    int p[2], code;
    signal(SIGPIPE, SIG_IGN);               /* Step 28：不忽略的話，寫到沒人讀的 pipe 就被結束了，看不到 -32 */
    int r = pipe(p);
    int w = write(p[1], "hello", 5);
    int n = read(p[0], got, 100);           /* 有 5 個就回 5 個，不等湊滿 100 */
    puts("pipe: pipe() = "); putd(r); puts(", fds "); putd(p[0]); puts(" and "); putd(p[1]);
    puts("; write 5 = "); putd(w); puts(", read 100 = "); putd(n); puts("\n");
    check(r == 0 && p[0] == 3 && p[1] == 4 && w == 5 && n == 5 && got[0] == 'h');

    int e1 = read(p[1], got, 1), e2 = write(p[0], "x", 1);
    write(p[1], "bye", 3);
    close(p[1]);
    n = read(p[0], got, 100);
    int eof = read(p[0], got, 100);
    puts("pipe: read(write end) = "); putd(e1); puts(", write(read end) = "); putd(e2);
    puts("; write end closed: read = "); putd(n); puts(", then "); putd(eof); puts("\n");
    check(e1 == -EBADF && e2 == -EBADF && n == 3 && eof == 0);
    close(p[0]);

    pipe(p);
    close(p[0]);
    w = write(p[1], "x", 1);
    puts("pipe: read end closed: write = "); putd(w); puts("\n");
    check(w == -EPIPE);
    close(p[1]);

    for (int i = 0; i < BIG; i++) big[i] = (char)(i % 251);
    pipe(p);
    int pid = fork();
    if (pid == 0) {
        close(p[0]);
        return write(p[1], big, BIG) == BIG ? 0 : 1;     /* 512 一次放不下：睡、被叫醒，好幾次 */
    }
    close(p[1]);                            /* 不關的話，下面的 read 永遠等不到 0 */
    int total = 0, same = 1;
    sleep(50);                              /* 讓子行程先寫到滿、睡著 */
    while ((n = read(p[0], got, 100)) > 0) {
        for (int i = 0; i < n; i++) same &= got[i] == (char)((total + i) % 251);
        total += n;
    }
    wait(pid, &code);
    puts("pipe: a child wrote 1600 bytes, the parent read "); putd(total);
    puts(same ? " in order, then 0; exit code " : " OUT OF ORDER; exit code "); putd(code); puts("\n");
    check(total == BIG && same && code == 0);
    close(p[0]);

    pipe(p);
    pid = fork();
    if (pid == 0) {                         /* 一個字都不讀就走：等著寫的人要醒過來 */
        close(p[1]);
        sleep(100);
        return 0;
    }
    close(p[0]);
    w = write(p[1], big, BIG);
    int w2 = write(p[1], big, 1);
    wait(pid, &code);
    puts("pipe: the reader left while we were blocked: write 1600 = "); putd(w); puts(", then "); putd(w2); puts("\n");
    check(w == 512 && w2 == -EPIPE);
    close(p[1]);

    int d1 = dup2(2, 5), d2 = dup2(5, 5), d3 = dup2(6, 1), d4 = dup2(1, 32);
    write(5, "pipe: this line went to fd 5, a copy of fd 2\n", 45);
    int c1 = close(5), c2 = close(5);
    puts("pipe: dup2(2, 5) = "); putd(d1); puts(", dup2(5, 5) = "); putd(d2); puts(", dup2(6, 1) = "); putd(d3);
    puts(", dup2(1, 32) = "); putd(d4); puts("; close(5) = "); putd(c1); puts(", again = "); putd(c2); puts("\n");
    check(d1 == 5 && d2 == 5 && d3 == -EBADF && d4 == -EBADF && c1 == 0 && c2 == -EBADF);
    return ok ? 0 : 1;                      /* 沒關的 fd 由 kernel 關 */
}
