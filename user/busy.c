/* =============================================================================
 * busy.c — 一直進 kernel 的工作，兩份一起做（Step 43）
 * =============================================================================
 *  busy memory | heap | fork | pipe | getpid | talk | crowd [幾份]。結束碼 0 = 每一份的結果都對。快慢由 kernel 的開機測試量。
 * ========================================================================== */
#include "ulib.h"

/* 要 16 頁、每一頁寫一個字、還掉。拿到的要全是 0 */
static int memory(int n) {
    int bad = 0;
    while (n--) {
        char *p = (char *)mmap(-1, 16 * 4096, 0);
        if ((int)p < 0) return 1;
        for (int i = 0; i < 16; i++) {
            bad |= *(int *)(p + i * 4096) != 0;
            *(int *)(p + i * 4096) = n;
        }
        bad |= munmap((int)p) != 0;
    }
    return bad;
}

/* heap 一次長一頁，寫上號碼；最後全部看一遍 */
static int heap(int n) {
    int bad = 0;
    int *base = (int *)((sbrk(0) + 4095) & ~4095);
    sbrk((int)base - sbrk(0));
    for (int i = 0; i < n; i++) {
        bad |= sbrk(4096) != (int)(base + i * 1024);
        bad |= base[i * 1024] != 0;
        base[i * 1024] = getpid() + i;
    }
    for (int i = 0; i < n; i++) bad |= base[i * 1024] != getpid() + i;
    return bad;
}

/* heap 縮不回去，所以每一輪換一個行程，結束時全部還掉 */
static int heaps(int n) {
    int bad = 0;
    while (n--) {
        int code = -1, pid = fork();
        if (pid == 0) exit(heap(500));
        wait(pid, &code);
        bad |= code != 0;
    }
    return bad;
}

/* 生一個，兩邊各寫 8 頁（每一頁都要分開），收掉它 */
static int forks(int n) {
    static int page[8 * 1024];
    int bad = 0;
    while (n--) {
        int code = -1, pid = fork();
        if (pid == 0) {
            for (int i = 0; i < 8; i++) page[i * 1024] += 1;
            exit(page[7 * 1024] & 63);
        }
        if (pid < 0) return 1;
        for (int i = 0; i < 8; i++) page[i * 1024] += 1;
        wait(pid, &code);
        bad |= code != (page[7 * 1024] & 63);
    }
    return bad;
}

/* 自己寫、自己讀，一次 512 bytes（環裡放得下，不會睡）*/
static int pipes(int n) {
    int fd[2], bad = 0;
    static char out[512], in[512];
    if (pipe(fd) != 0) return 1;
    for (int i = 0; i < 512; i++) out[i] = (char)(i + getpid());
    while (n--) {
        bad |= write(fd[1], out, 512) != 512;
        bad |= read(fd[0], in, 512) != 512;
        bad |= in[0] != out[0] || in[511] != out[511];
        in[0] = in[511] = 0;
    }
    close(fd[0]);
    close(fd[1]);
    return bad;
}

/* 一人一句：每一次都是一個睡著、另一個叫醒他。叫醒的那一刻他正要睡下去，漏掉的話兩個就一直等 */
static int talk(int n) {
    int there[2], back[2], code = -1, bad = 0, pid;
    char c = 0;
    if (pipe(there) != 0 || pipe(back) != 0) return 1;
    if ((pid = fork()) == 0) {
        close(there[1]);
        while (read(there[0], &c, 1) == 1) write(back[1], &c, 1);
        exit(0);
    }
    close(there[0]);
    for (int i = 0; i < n; i++) {
        char say = (char)i;
        bad |= write(there[1], &say, 1) != 1 || read(back[0], &c, 1) != 1 || c != say;
    }
    close(there[1]);
    wait(pid, &code);
    close(back[0]);
    close(back[1]);
    return bad | code;
}

/* 兩個寫、兩個讀，同一條 pipe：睡著的和叫醒的都不只一個。每個 byte 剛好給一個人 */
static int crowd(int n) {
    int p[2], sum[2], got[2], all[2] = { 0, 0 }, pid[4], bad = 0;
    if (pipe(p) != 0 || pipe(sum) != 0) return 1;
    for (int k = 0; k < 4; k++) {
        if ((pid[k] = fork()) == 0) {
            unsigned char c = 0;
            close(p[k < 2 ? 0 : 1]);
            for (int i = 0; k < 2 && i < n; i++) {
                c = (unsigned char)i;
                if (write(p[1], (char *)&c, 1) != 1) exit(1);
            }
            got[0] = got[1] = 0;
            while (k >= 2 && read(p[0], (char *)&c, 1) == 1) {
                got[0]++;
                got[1] += c;
            }
            if (k >= 2) write(sum[1], (char *)got, sizeof got);
            exit(0);
        }
        if (pid[k] < 0) return 1;           /* 位址空間不夠了；我們一結束，別人也都讀到檔尾 */
    }
    close(p[0]);
    close(p[1]);
    for (int k = 0; k < 2; k++) {
        bad |= read(sum[0], (char *)got, sizeof got) != sizeof got;
        all[0] += got[0];
        all[1] += got[1];
    }
    for (int i = 0; i < n; i++) all[1] -= 2 * (i & 255);
    for (int k = 0, code = -1; k < 4; k++) bad |= wait(pid[k], &code) != 0 || code != 0;
    close(sum[0]);
    close(sum[1]);
    return bad | (all[0] != 2 * n) | (all[1] != 0);
}

static int calls(int n) {
    int me = getpid(), bad = 0;
    while (n--) bad |= getpid() != me;
    return bad;
}

static int same(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

static const struct { const char *name; int (*fn)(int); int n; } work[] = {
    { "memory", memory, 2000 }, { "heap", heaps, 40 }, { "fork", forks, 1000 }, { "pipe", pipes, 20000 }, { "getpid", calls, 200000 }, { "talk", talk, 20000 }, { "crowd", crowd, 20000 },
};

int main(int argc, char **argv) {
    int copies = argc > 2 ? argv[2][0] - '0' : 2, bad = 1, pid[8];
    for (unsigned k = 0; argc > 1 && k < sizeof work / sizeof work[0]; k++) {
        if (!same(argv[1], work[k].name)) continue;
        bad = 0;
        for (int i = 0; i < copies; i++) {
            if ((pid[i] = fork()) == 0) exit(work[k].fn(work[k].n));
        }
        for (int i = 0; i < copies; i++) {
            int code = -1;
            wait(pid[i], &code);
            bad |= code != 0;
        }
    }
    if (bad) puts("busy: WRONG, or no such work\n");
    return bad;
}
