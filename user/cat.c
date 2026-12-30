/* =============================================================================
 * cat.c — 印出檔案（Step 24；Step 21 起是 shell 的內建指令，現在是磁碟上的程式）
 * =============================================================================
 *  cat FILE…：檔名從 argv 來。每個檔案 open、read 到 0、close。結束碼 0，有任何一個失敗就是 1。
 *  沒有檔名（Step 27）：讀標準輸入到檔尾，所以可以放在管線中間。寫不出去（下一段已經結束）就停。
 * ========================================================================== */
#include "ulib.h"

static char buf[512];

static int fail(const char *name, const char *why) {      /* 錯誤印到 fd 2：不混進管線的資料裡 */
    eputs("cat: ");
    eputs(name);
    eputs(why);
    return 1;
}

static int copy(int fd, const char *name) {
    /* Step 37：只讀到「開始的時候」的檔尾。不然 cat a >> a 一邊讀一邊變長，永遠讀不完，直到硬碟滿。
     * pipe 與鍵盤沒有檔尾可以問（負的），讀到 0 為止 */
    int n, left = lseek(fd, 0, SEEK_END);
    if (left >= 0) lseek(fd, 0, SEEK_SET);
    while (left != 0 && (n = read(fd, buf, left > 0 && left < (int)sizeof buf ? left : (int)sizeof buf)) > 0) {
        if (left > 0) left -= n;
        if (write(1, buf, n) != n) {
            fail(name, ": write error\n");
            return 2;                       /* 下一段已經結束，或磁碟滿了：後面的檔案也不用讀了 */
        }
    }
    return left != 0 && n < 0 ? fail(name, ": read error\n") : 0;
}

static int cat(const char *name) {
    int fd = open(name);
    if (fd < 0) {
        return fail(name, fd == -ENOENT || fd == -ENAMETOOLONG ? ": no such file\n" : ": cannot open\n");
    }
    int bad = copy(fd, name);
    close(fd);
    return bad;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        return copy(0, "standard input");
    }
    int bad = 0;
    for (int i = 1; i < argc; i++) {
        int r = cat(argv[i]);
        if (r == 2) {
            return 1;
        }
        bad |= r;
    }
    return bad;
}
