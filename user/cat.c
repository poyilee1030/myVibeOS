/* =============================================================================
 * cat.c — 印出檔案（Step 24；Step 21 起是 shell 的內建指令，現在是磁碟上的程式）
 * =============================================================================
 *  cat FILE…：檔名從 argv 來。每個檔案 open、read 到 0、close。結束碼 0，有任何一個失敗就是 1。
 * ========================================================================== */
#include "ulib.h"

static char buf[512];

static int cat(const char *name) {
    int fd = open(name);
    if (fd < 0) {
        puts("cat: ");
        puts(name);
        puts(fd == -ENOENT || fd == -ENAMETOOLONG ? ": no such file\n" : ": cannot open\n");
        return 1;
    }
    int n;
    while ((n = read(fd, buf, sizeof buf)) > 0) {
        write(1, buf, n);
    }
    close(fd);
    if (n < 0) {
        puts("cat: ");
        puts(name);
        puts(": read error\n");
        return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        puts("usage: cat <file>...\n");
        return 1;
    }
    int bad = 0;
    for (int i = 1; i < argc; i++) {
        bad |= cat(argv[i]);
    }
    return bad;
}
