/* =============================================================================
 * signal.c — signal 的測試（Step 28）
 * =============================================================================
 *  每一段都用一個子行程當「另一個人」：它睡一下再送 signal 過來，或等著被送。
 *  結束碼 0 = 全部和預期一樣。「signal again」是 exec 測試用的：第二次跑同一個檔案。
 * ========================================================================== */
#include "ulib.h"

static int ok = 1;
static volatile int calls, last, depth, deepest;

static void check(int good) { ok &= good; }

static void handler(int sig) {
    calls++;
    last = sig;
    if (++depth > deepest) deepest = depth;
    if (calls == 1 && sig == SIGTERM) {
        kill(getpid(), SIGTERM);            /* 還在處理函式裡又收到同一個：要等這一次做完 */
    }
    depth--;
}

/* 子行程：等 ms 毫秒，送 sig 給父行程，再等 ms 毫秒、以 7 結束 */
static int poke(int sig, int ms) {
    int parent = getpid(), pid = fork();
    if (pid == 0) {
        sleep(ms);
        kill(parent, sig);
        sleep(ms);
        exit(7);
    }
    return pid;
}

/* 子行程跑 fn；50 ms 後送 sig 給它，回傳它的結束碼 */
static int victim(void (*fn)(void), int sig) {
    int code = -99, pid = fork();
    if (pid == 0) {
        fn();
        exit(0);
    }
    sleep(50);
    if (sig) kill(pid, sig);
    wait(pid, &code);
    return code;
}

static void spin(void)    { for (;;) { } }
static void nap(void)     { sleep(60000); }
static void refuse(void)  { signal(SIGTERM, SIG_IGN); kill(getpid(), SIGTERM); spin(); }
static void again(void)   { char *argv[] = { "signal", "again", 0 }; signal(SIGINT, handler); execv("/SIGNAL.ELF", argv); }

static void write_nobody(void) {
    int p[2];
    pipe(p);
    close(p[0]);
    write(p[1], "x", 1);                    /* 不會回來 */
}

/* 假的 signal 框架：cs、ss 是 kernel 的，eflags 關中斷、IOPL 3。kernel 照單全收的話，landed 就在 ring 0 執行 */
static unsigned fake[21];
static char fake_stack[512];

static void landed(void) {
    unsigned cs, ef;
    __asm__ volatile ("mov %%cs, %0; pushf; pop %1" : "=r"(cs), "=r"(ef));
    /* 只印現成的字串：在 ring 0 的話 esp 還是 kernel 的堆疊，putd 放在堆疊上的數字交給 write 會被擋掉 */
    puts("signal: sigreturn with cs = 8, IF = 0, IOPL = 3: came back in ring ");
    puts((cs & 3) == 3 ? "3" : "0");
    puts(ef & 0x200 ? ", interrupts on" : ", interrupts OFF");
    puts(ef & 0x3000 ? ", IOPL not 0\n" : ", IOPL 0\n");
    exit((cs & 3) == 3 && (ef & 0x3200) == 0x200 ? 0 : 1);
}

static void forge(void) {
    for (int i = 1; i <= 4; i++) fake[i] = 0x10;                    /* gs fs es ds */
    fake[15] = (unsigned)landed;
    fake[16] = 0x08;
    fake[17] = 0x3002;
    fake[18] = (unsigned)(fake_stack + sizeof fake_stack - 16);
    fake[19] = 0x10;
    __asm__ volatile ("mov %0, %%esp; int $0x80" : : "r"(fake), "a"(SYS_SIGRETURN));
}

static void no_frame(void) {                /* esp 是壞的：讀不到框架 */
    __asm__ volatile ("mov $0x1000, %%esp; int $0x80" : : "a"(SYS_SIGRETURN));
}

static void no_stack(void) {                /* esp 指著 kernel：框架不能寫過去 */
    signal(SIGINT, handler);
    __asm__ volatile ("mov $0x20000, %esp; 1: jmp 1b");
}

/* 單步：EFLAGS 的 TF 任何程式都能自己打開（popf 不用特權），之後每做完一條指令就 #DB。
 * 沒有除錯器在接，所以和除以 0 一樣：只結束這個程式，不能讓整台停下來 */
static void step(void) {
    __asm__ volatile ("pushfl; orl $0x100, (%%esp); popfl; nop" : : : "cc", "memory");
}

static void step_syscall(void) {            /* TF 開著進 kernel：在 ring 3 才 #DB，不是在 kernel 裡 */
    __asm__ volatile ("pushfl; orl $0x100, (%%esp); popfl; int $0x80" : : "a"(SYS_GETPID) : "cc", "memory");
}

int main(int argc, char **argv) {
    (void)argv;
    int code, p[2];
    if (argc > 1) {                         /* exec 之後：處理函式應該回到預設，這一行就結束，130 */
        kill(getpid(), SIGINT);
        return 1;
    }
    signal(SIGINT, handler);
    int pid = poke(SIGINT, 50);
    unsigned a = 0, b = 0;
    while (!calls) {                        /* 不呼叫 kernel：靠時鐘中斷回來的路上處理 */
        a += 3;
        b += 3;
    }
    puts("signal: a loop in ring 3 was interrupted by signal "); putd(last);
    puts(a == b ? ", then went on where it was\n" : ", and its registers CHANGED\n");
    check(calls == 1 && last == SIGINT && a == b);
    wait(pid, &code);

    pipe(p);
    char c;
    pid = poke(SIGINT, 50);
    int r1 = sleep(60000);
    wait(pid, &code);
    pid = poke(SIGINT, 50);
    int r2 = read(p[0], &c, 1);
    wait(pid, &code);
    pid = poke(SIGINT, 50);
    int r3 = wait(pid, &code), r4 = wait(pid, &code);
    puts("signal: interrupted: sleep = "); putd(r1); puts(", read = "); putd(r2); puts(", wait = "); putd(r3);
    puts("; wait again = "); putd(r4); puts(", exit code "); putd(code); puts("\n");
    check(r1 == -EINTR && r2 == -EINTR && r3 == -EINTR && r4 == 0 && code == 7 && calls == 4);
    close(p[0]);
    close(p[1]);

    calls = 0;
    signal(SIGTERM, handler);
    kill(getpid(), SIGTERM);
    puts("signal: the same signal inside its handler: "); putd(calls); puts(" calls, "); putd(deepest); puts(" at a time\n");
    check(calls == 2 && deepest == 1);
    signal(SIGTERM, SIG_IGN);
    int r5 = kill(getpid(), SIGTERM);
    puts("signal: ignored: kill = "); putd(r5); puts(", still "); putd(calls); puts(" calls\n");
    check(r5 == 0 && calls == 2);
    signal(SIGTERM, SIG_DFL);
    signal(SIGINT, SIG_DFL);

    int c1 = victim(spin, SIGINT), c2 = victim(nap, SIGTERM), c3 = victim(refuse, SIGKILL);
    int c4 = victim(write_nobody, 0), c5 = victim(again, 0);
    puts("signal: exit codes: loop "); putd(c1); puts(", asleep "); putd(c2); puts(", ignores SIGTERM "); putd(c3);
    puts(", writes to nobody "); putd(c4); puts(", handler lost in exec "); putd(c5); puts("\n");
    check(c1 == 130 && c2 == 143 && c3 == 137 && c4 == 141 && c5 == 130);

    int e1 = signal(SIGKILL, SIG_IGN), e2 = kill(getpid(), 5), e3 = kill(0, SIGTERM), e4 = kill(9999, SIGTERM);
    puts("signal: signal(9) = "); putd(e1); puts(", kill(me, 5) = "); putd(e2); puts(", kill(0) = "); putd(e3);
    puts(", kill(9999) = "); putd(e4); puts("\n");
    check(e1 == -EINVAL && e2 == -EINVAL && e3 == -EPERM && e4 == -ESRCH);
    int g1 = setpgid(0, 9999), g2 = setpgid(1, 0), g3 = tcsetpgrp(9999);
    puts("signal: setpgid(0, 9999) = "); putd(g1); puts(", setpgid(1, 0) = "); putd(g2); puts(", tcsetpgrp(9999) = "); putd(g3); puts("\n");
    check(g1 == -EPERM && g2 == -ESRCH && g3 == -ESRCH);

    int f1 = victim(forge, 0), f2 = victim(no_frame, 0), f3 = victim(no_stack, SIGINT);
    puts("signal: forged frame "); putd(f1); puts(", no frame "); putd(f2); puts(", no stack for the handler "); putd(f3); puts("\n");
    check(f1 == 0 && f2 == -1 && f3 == -1);

    int t1 = victim(step, 0), t2 = victim(step_syscall, 0);
    puts("signal: single-stepping itself "); putd(t1); puts(", and into a system call "); putd(t2); puts("\n");
    check(t1 == -1 && t2 == -1);
    return ok ? 0 : 1;
}
