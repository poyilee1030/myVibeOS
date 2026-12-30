/* =============================================================================
 * spawn.c — 行程的 system call：spawn、wait（Step 20）
 * =============================================================================
 *  在 ring 3 啟動別的程式、等它們結束。COUNTER.ELF（Step 17）會把自己的 pid 當結束碼，
 *  所以「wait 拿到的結束碼 = 那個子行程的 pid」就證明收到的是對的那一個。
 *  最後 spawn 一個子行程、不等它就結束：父行程不在了，kernel 把它交給 pid 0（kernel 那邊的測試去收）。
 *  子行程會在任何時候印字，所以每一行先在 line[] 裡組好、用一次 write 印出去（和 counter.c 一樣），
 *  而且先把要印的結果都算完（wait 會讓子行程跑）再組這一行。
 * ========================================================================== */
#include "ulib.h"

static char line[96];
static int len;

static void s(const char *t) {                /* 接一段字 */
    while (*t && len < (int)sizeof line) line[len++] = *t++;
}

static void d(int v) {                        /* 接一個有號整數 */
    char b[12];
    int i = sizeof b;
    unsigned u = v < 0 ? -(unsigned)v : (unsigned)v;
    do { b[--i] = (char)('0' + u % 10); u /= 10; } while (u);
    if (v < 0) b[--i] = '-';
    while (i < (int)sizeof b && len < (int)sizeof line) line[len++] = b[i++];
}

static void begin(void) { len = 0; s("spawn: "); }
static void end(void)   { s("\n"); write(1, line, len); }

int main(void) {
    int code1, code2, code3;
    int a = spawn("/COUNTER.ELF");
    int b = spawn("/COUNTER.ELF");             /* 兩份同時存在：等第一份的時候兩份輪流跑 */
    begin(); s("spawn(\"COUNTER.ELF\") twice = "); d(a); s(" "); d(b); end();
    int ra = wait(a, &code1);
    int rb = wait(b, &code2);
    begin(); s("wait("); d(a); s(") = "); d(ra); s(", code "); d(code1); end();
    begin(); s("wait("); d(b); s(") = "); d(rb); s(", code "); d(code2); end();

    int e1 = spawn("nosuch.elf");
    begin(); s("spawn(\"nosuch.elf\") = "); d(e1); end();
    int e2 = spawn("/BAD.ELF");
    begin(); s("spawn(\"BAD.ELF\") = "); d(e2); end();

    int keep = 42;
    int w1 = wait(a, &keep);                  /* 已經收走了：不再是子行程；失敗的 wait 不該動 keep */
    int w2 = wait(0, &code1);                 /* pid 0 不是我的子行程 */
    int w3 = wait(getpid(), &code1);
    begin(); s("wait("); d(a); s(") again = "); d(w1); s(" (code left as "); d(keep);
    s("), wait(0) = "); d(w2); s(", wait(myself) = "); d(w3); end();

    int c = spawn("/COUNTER.ELF");
    int bad = wait(c, (int *)0x00100000);     /* 放結束碼的地方不能寫：先擋下，不等 */
    int good = wait(c, &code3);
    begin(); s("wait("); d(c); s(", kernel address) = "); d(bad);
    s(", then wait("); d(c); s(") = "); d(good); s(", code "); d(code3); end();

    int orphan = spawn("/COUNTER.ELF");
    begin(); s("spawned "); d(orphan); s(" and exits without waiting for it"); end();
    return orphan;
}
