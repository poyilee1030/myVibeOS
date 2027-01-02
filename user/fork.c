/* =============================================================================
 * fork.c — fork 與 exec 的測試（Step 26）
 * =============================================================================
 *  每一段都是「fork、子行程做一件事、結束，父行程 wait 之後再印」，所以誰先印是固定的。
 *  最後一段同時留 23 個子行程，把行程表用滿。結束碼 0 = 全部和預期一樣。
 * ========================================================================== */
#include "ulib.h"

static int value = 1;          /* 在 .data：fork 之後先共用，誰寫誰才有自己的一份 */
static char page[4096 * 2];    /* .bss：父行程沒碰過，子行程直接拿來 read */
static int ok = 1;

static void check(int good) { ok &= good; }

static int reap(int pid) {
    int code = -99;
    if (wait(pid, &code) != 0) puts("fork: WAIT FAILED\n");
    return code;
}

static void report(int pid, const char *what) {   /* 「fork: child 43 became X, exit code 43」 */
    int code = reap(pid);
    puts("fork: child "); putd(pid); puts(what); putd(code); puts("\n");
    check(code == (what[8] == 'C' ? pid : 3));
}

int main(void) {
    int pid = fork();
    if (pid == 0) {
        value = 2;
        puts("fork: child: fork() = 0, value = "); putd(value); puts("\n");
        return 7;
    }
    int code = reap(pid);
    puts("fork: parent: fork() = "); putd(pid); puts(", exit code "); putd(code);
    puts(", value is still "); putd(value); puts("\n");
    check(code == 7 && value == 1);

    int fd = open("/notes.txt");
    pid = fork();
    if (pid == 0) {
        int n = read(fd, page + 4096, 10);
        puts("fork: child read "); putd(n); puts(" bytes: \"");
        if (n > 0) write(1, page + 4096, n);
        puts("\"\n");
        return n;
    }
    check(reap(pid) == 10);
    int n = read(fd, page, 10);
    puts("fork: parent reads on from there: \"");
    if (n > 0) write(1, page, n);
    puts("\"\n");
    check(n == 10 && page[4096] == 0);   /* 子行程讀到的字沒有跑進父行程的頁 */
    close(fd);

    pid = fork();
    if (pid == 0) {
        *(volatile char *)0x40000000 = 0;       /* text 的第一個 byte */
        return 0;
    }
    code = reap(pid);
    puts("fork: the child that wrote to its text page was killed, code "); putd(code); puts("\n");
    check(code == -1);

    char *none[] = { "x", 0 };
    int e1 = execv("nosuch.elf", none), e2 = execv("/notes.txt", none), e3 = execv((const char *)0x00100000, none);
    puts("fork: exec(\"nosuch.elf\") = "); putd(e1);
    puts(", exec(\"notes.txt\") = "); putd(e2);
    puts(", exec(kernel address) = "); putd(e3); puts(", still here\n");
    check(e1 == -ENOENT && e2 == -ENOEXEC && e3 == -EFAULT);

    pid = fork();
    if (pid == 0) return execv("/COUNTER.ELF", 0);
    report(pid, " became COUNTER.ELF, exit code ");
    char *args[] = { "args", "from", "exec", 0 };
    pid = fork();
    if (pid == 0) return execv("/ARGS.ELF", args);
    report(pid, " became ARGS.ELF, exit code ");
    char *cat[] = { "cat", "readme.txt", 0 };
    pid = fork();
    if (pid == 0) return execv("/CAT.ELF", cat);
    code = reap(pid);
    puts("fork: fork + exec cat readme.txt, exit code "); putd(code); puts("\n");
    check(code == 0);

    int kids[24], k = 0;
    for (; k < 24; k++) {
        kids[k] = fork();
        if (kids[k] == 0) {
            sleep(300);                         /* 睡著：等父行程 fork 到滿 */
            return k + 1;
        }
        if (kids[k] < 0) break;
    }
    puts("fork: "); putd(k); puts(" children at the same time, then fork() = "); putd(k < 24 ? kids[k] : 0); puts("\n");
    check(k == 23 && kids[23] == -ENOMEM);
    int sum = 0;
    for (int i = 0; i < k; i++) sum += reap(kids[i]);
    puts("fork: collected "); putd(k); puts(", the exit codes add up to "); putd(sum); puts("\n");
    check(sum == 276);
    return ok ? 0 : 1;
}
