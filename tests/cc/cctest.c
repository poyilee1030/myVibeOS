/* =============================================================================
 * cctest.c — CCTEST.ELF：硬碟的 /T 與 /SRC 裡每一個 .C，用 CC 編、跑，和答案比（Step 58）
 * =============================================================================
 *  答案有兩種：/T 裡有同名的 .ELF，就是 gcc 從同一份原始碼編的，也跑一次，印出來的與結束碼都要一樣；
 *  不然看 /T 裡的 .TXT：第一行是結束碼，後面是它該印的（scripts/cc_gen.py 算的）。都沒有的只編不跑（要人打字的遊戲）。
 *  /SRC 是附在硬碟上的範例（Step 59），要和 /LIB.C 一起編。
 *  只在測試用的硬碟上（scripts/cc-disk.py），平常的映像沒有它。
 * ========================================================================== */
#include "ulib.h"

static char a[16384], b[16384];

/* 跑一個程式，標準輸出寫到檔案 out。回結束碼 */
static int run(char *const argv[], const char *out) {
    int code = -1, pid = fork();
    if (pid == 0) {
        int fd = creat(out);
        dup2(fd, 1);
        close(fd);
        execv(argv[0], argv);
        exit(127);
    }
    if (pid < 0 || wait(pid, &code) < 0) return -1;
    return code;
}

static int all_of(const char *name, char *to) {
    int fd = open(name), n, got = 0;
    if (fd < 0) return fd;
    while (got < 16384 && (n = read(fd, to + got, 16384 - got)) > 0) got += n;
    close(fd);
    return got;
}

/* dir + "FIB.C" 去掉 .C + tail */
static char *named(char *to, const char *dir, const char *name, const char *tail) {
    int n = 0;
    while (*dir) to[n++] = *dir++;
    while (*name && *name != '.') to[n++] = *name++;
    do to[n++] = *tail; while (*tail++);
    return to;
}

static int compiling;                     /* 編譯一共花了幾毫秒 */

/* 回 1 = 對 */
static int test(const char *dir, const char *name, int lib) {
    char source[32], other[32], text[32];
    char *compile[] = { "/CC.ELF", lib ? "/LIB.C" : source, lib ? source : "/X.ELF", lib ? "/X.ELF" : 0, 0 }, *arg = lib ? "/NOTES.TXT" : 0, *mine[] = { "/X.ELF", arg, 0 }, *theirs[] = { other, arg, 0 };
    int code, want, n, m, same, fd;
    unsigned before = now_ms();
    named(source, dir, name, ".C");
    named(other, "/T/", name, ".ELF");
    named(text, "/T/", name, ".TXT");
    code = run(compile, "/X.TXT");
    before = now_ms() - before;
    compiling += (int)before;
    puts("cctest: ");
    puts(source);
    if (code != 0) {
        puts(": DOES NOT COMPILE\n");
        return 0;
    }
    int gcc = (fd = open(other)) >= 0;
    if (!gcc && (fd = open(text)) < 0) {
        puts(": compiles\n");
        return 1;
    }
    close(fd);
    code = run(mine, "/X.TXT");
    n = all_of("/X.TXT", a);
    if (gcc) {
        want = run(theirs, "/Y.TXT");
        m = all_of("/Y.TXT", b);
        same = n == m && code == want;
        for (int k = 0; k < n && same; k++) same = a[k] == b[k];
    } else {
        int k = 0;
        want = 0;
        m = all_of(text, b);
        while (b[k] != '\n') want = want * 10 + b[k++] - '0';
        k++;
        same = n == m - k && (code & 255) == want;
        for (int j = 0; j < n && same; j++) same = a[j] == b[j + k];
    }
    puts(same ? gcc ? ": same as gcc, " : ": right, " : ": WRONG, ");
    putd(n);
    puts(" bytes, code ");
    putd(code);
    if (name[0] == 'B') {                 /* BIG.C：五百行的那一個 */
        puts(", compiled in ");
        putd((int)before);
        puts(" ms");
    }
    puts("\n");
    unlink("/X.ELF");
    return same;
}

int main(void) {
    static const char *const dirs[] = { "/T/", "/SRC/" };
    struct dirent d;
    int bad = 0, done = 0;
    for (int k = 0; k < 2; k++) {
        for (int i = 0; readdir(k ? "/SRC" : "/T", i, &d) == 1; i++) {
            int len = strlen(d.name);
            if (len < 3 || d.name[len - 2] != '.' || d.name[len - 1] != 'C') continue;
            done++;
            bad += !test(dirs[k], d.name, k);
        }
    }
    unlink("/X.ELF");
    unlink("/X.TXT");
    unlink("/Y.TXT");
    puts("cctest: ");
    putd(done);
    puts(" programs, ");
    putd(bad);
    puts(" wrong; compiling took ");
    putd(compiling);
    puts(" ms\n");
    return bad != 0;
}
