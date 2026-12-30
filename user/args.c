/* =============================================================================
 * args.c — 印出自己收到的參數；帶 -t 時測試 spawnv（Step 24）
 * =============================================================================
 *  平常：印「args: argc = N: [argv[0]] [argv[1]] …」，結束碼是 argc（argv[argc] 不是 0 的話是 -1）。
 *  -t ：啟動自己與別人、試各種錯誤。每一行先把結果算完再印：wait 的時候子行程也在印字。
 * ========================================================================== */
#include "ulib.h"

#define KERNEL ((char *)0x00100000)          /* kernel 的 page directory：ring 3 不能讀 */

static int run(const char *name, char *const argv[], int *pid) {
    int code = -100;
    *pid = argv ? spawnv(name, argv) : spawn(name);
    if (*pid > 0) wait(*pid, &code);
    return code;
}

static void end(void) { puts("\n"); }

static int test(void) {
    int pid, code;
    char *four[] = { "args", "one", "two words", "", 0 };
    code = run("/ARGS.ELF", four, &pid);
    puts("args: spawnv with 4 arguments = "); putd(pid); puts(", exit code "); putd(code); end();
    int ok = code == 4;

    code = run("/ARGS.ELF", 0, &pid);
    puts("args: spawn without argv = "); putd(pid); puts(", exit code "); putd(code); end();
    ok &= code == 1;

    char *nine[] = { "args", "1", "2", "3", "4", "5", "6", "7", "8", 0 };
    int many = spawnv("/ARGS.ELF", nine);
    nine[8] = 0;
    code = run("/ARGS.ELF", nine, &pid);
    puts("args: spawnv with 8 arguments = "); putd(pid); puts(", exit code "); putd(code);
    puts("; with 9 = "); putd(many); end();
    ok &= code == 8 && many == -E2BIG;

    /* "x" 與它的 0 佔 2 bytes，剩下 254：253 個字加結尾的 0 剛好，再多一個就放不下 */
    static char text[256];
    for (int i = 0; i < 254; i++) text[i] = 'a';
    char *big[] = { "x", text, 0 };
    int over = spawnv("/COUNTER.ELF", big);
    text[253] = 0;
    code = run("/COUNTER.ELF", big, &pid);     /* COUNTER 不看參數，結束碼是它的 pid */
    puts("args: 256 bytes of strings = "); putd(pid); puts(", exit code "); putd(code);
    puts("; 257 bytes = "); putd(over); end();
    ok &= code == pid && over == -E2BIG;

    char *evil[] = { "args", KERNEL, 0 };
    int e1 = spawnv("/ARGS.ELF", (char *const *)KERNEL);
    int e2 = spawnv("/ARGS.ELF", evil);
    puts("args: argv in the kernel = "); putd(e1); puts(", argv[1] in the kernel = "); putd(e2); end();
    ok &= e1 == -EFAULT && e2 == -EFAULT;
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc == 2 && argv[1][0] == '-' && argv[1][1] == 't' && !argv[1][2]) {
        return test();
    }
    puts("args: argc = ");
    putd(argc);
    puts(":");
    for (int i = 0; i < argc; i++) {
        puts(" [");
        puts(argv[i]);
        puts("]");
    }
    end();
    return argv[argc] == 0 ? argc : -1;
}
