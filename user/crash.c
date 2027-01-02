/* =============================================================================
 * crash.c — 每一種會改硬碟的動作各做一次（Step 39）
 * =============================================================================
 *  scripts/crash-test.py 把這段時間的每一次寫入都錄下來，再假裝在其中任何一次之後斷電。
 *  結束碼 0 = 每一個動作都成功。
 * ========================================================================== */
#include "ulib.h"

static char text[1400];
static int bad;

static void did(const char *what, int ok) {
    puts("crash: ");
    puts(what);
    puts(ok ? "\n" : ": FAILED\n");
    bad |= !ok;
}

int main(void) {
    for (int i = 0; i < (int)sizeof text; i++) text[i] = (char)('a' + i % 26);

    did("mkdir", mkdir("/crash") == 0 && chdir("/crash") == 0);
    int fd = creat("a.txt");
    did("create", fd >= 0);
    did("first write", write(fd, text, 300) == 300);
    did("append over a sector boundary", write(fd, text, 512) == 512);
    did("overwrite in the middle", lseek(fd, 100, SEEK_SET) == 100 && write(fd, "OVERWRITTEN", 11) == 11);
    did("a write in three pieces", lseek(fd, 0, SEEK_END) == 812 && write(fd, text, 1400) == 1400);
    close(fd);

    char name[] = "f00";                        /* 14 個檔案剛好裝滿目錄的第一個 cluster；第 15 個要再接一個 */
    int made = 1;
    for (int i = 1; i < 14; i++) {
        name[1] = (char)('0' + i / 10);
        name[2] = (char)('0' + i % 10);
        int f = creat(name);
        made += f >= 0;
        close(f);
    }
    did("fill the directory", made == 14);
    fd = creat("grow");
    did("create in a full directory", fd >= 0);
    close(fd);
    did("mkdir in a directory", mkdir("inner") == 0);
    fd = creat("a.txt");
    did("empty a file", fd >= 0);
    close(fd);
    fd = creat("b.txt");
    did("write another file", write(fd, text, 512) == 512);
    close(fd);
    did("rename to a new name", rename("b.txt", "c.txt") == 0);       /* Step 57 */
    fd = creat("grow");
    did("write a new version", write(fd, text, 600) == 600);
    close(fd);
    did("rename over a file", rename("grow", "c.txt") == 0);          /* 兩個目錄項在不同的磁區，舊的那條鏈也要還 */
    did("unlink", unlink("c.txt") == 0);
    did("rmdir", rmdir("inner") == 0);
    puts(bad ? "crash: SOMETHING FAILED\n" : "crash: done\n");
    return bad;
}
