/* =============================================================================
 * cctest.c — CCTEST.ELF：硬碟的 /T 裡每一個 .C，用 CC 編、跑，和答案比（Step 58）
 * =============================================================================
 *  答案有兩種：旁邊有同名的 .ELF，就是 gcc 從同一份原始碼編的，也跑一次，印出來的與結束碼都要一樣；
 *  不然看 .TXT：第一行是結束碼，後面是它該印的（scripts/cc_gen.py 算的）。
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

/* "/T/FIB.C" → "/T/FIB" + tail */
static char *named(char *to, const char *name, const char *tail) {
    int n = 0;
    for (const char *s = "/T/"; *s; s++) to[n++] = *s;
    while (*name && *name != '.') to[n++] = *name++;
    do to[n++] = *tail; while (*tail++);
    return to;
}

int main(void) {
    struct dirent d;
    int bad = 0, done = 0;
    unsigned compiling = 0;
    for (int i = 0; readdir("/T", i, &d) == 1; i++) {
        char source[32], other[32], text[32];
        int len = strlen(d.name), code, want, n, m;
        if (len < 3 || d.name[len - 2] != '.' || d.name[len - 1] != 'C') continue;
        char *compile[] = { "/CC.ELF", named(source, d.name, ".C"), "/X.ELF", 0 }, *mine[] = { "/X.ELF", 0 }, *theirs[] = { named(other, d.name, ".ELF"), 0 };
        unsigned before = now_ms();
        code = run(compile, "/X.TXT");
        compiling += now_ms() - before;
        puts("cctest: ");
        puts(d.name);
        done++;
        if (code != 0) {
            puts(": DOES NOT COMPILE\n");
            bad++;
            continue;
        }
        code = run(mine, "/X.TXT");
        n = all_of("/X.TXT", a);
        int fd = open(other), same;
        if (fd >= 0) {
            close(fd);
            want = run(theirs, "/Y.TXT");
            m = all_of("/Y.TXT", b);
            same = n == m && code == want;
            for (int k = 0; k < n && same; k++) same = a[k] == b[k];
        } else {
            int k = 0;
            want = 0;
            m = all_of(named(text, d.name, ".TXT"), b);
            while (b[k] != '\n') want = want * 10 + b[k++] - '0';
            k++;
            same = n == m - k && code == want;
            for (int j = 0; j < n && same; j++) same = a[j] == b[j + k];
        }
        puts(same ? fd >= 0 ? ": same as gcc, " : ": right, " : ": WRONG, ");
        putd(n);
        puts(" bytes, code ");
        putd(code);
        puts("\n");
        bad += !same;
        unlink("/X.ELF");
    }
    unlink("/X.TXT");
    unlink("/Y.TXT");
    puts("cctest: ");
    putd(done);
    puts(" programs, ");
    putd(bad);
    puts(" wrong; compiling took ");
    putd((int)compiling);
    puts(" ms\n");
    return bad != 0;
}
