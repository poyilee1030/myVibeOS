/* =============================================================================
 * wc.c — 數行數、字數、bytes（Step 24）
 * =============================================================================
 *  wc FILE…：每個檔案一行「行數 字數 bytes 檔名」。行數是 '\n' 的個數；
 *  字是一段連續的非空白，而且可能剛好被切在兩次 read 之間，所以 in_word 要跨過緩衝區記住。
 * ========================================================================== */
#include "ulib.h"

static char buf[512];

static int wc(const char *name) {
    int fd = open(name);
    if (fd < 0) {
        puts("wc: ");
        puts(name);
        puts(fd == -ENOENT || fd == -ENAMETOOLONG ? ": no such file\n" : ": cannot open\n");
        return 1;
    }
    int lines = 0, words = 0, bytes = 0, in_word = 0, n;
    while ((n = read(fd, buf, sizeof buf)) > 0) {
        bytes += n;
        for (int i = 0; i < n; i++) {
            char c = buf[i];
            int space = c == ' ' || (c >= '\t' && c <= '\r');
            lines += c == '\n';
            words += !space && !in_word;             /* 從空白走進一個字的那一刻才算一個 */
            in_word = !space;
        }
    }
    close(fd);
    if (n < 0) {
        puts("wc: ");
        puts(name);
        puts(": read error\n");
        return 1;
    }
    putd(lines);
    puts(" ");
    putd(words);
    puts(" ");
    putd(bytes);
    puts(" ");
    puts(name);
    puts("\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        puts("usage: wc <file>...\n");
        return 1;
    }
    int bad = 0;
    for (int i = 1; i < argc; i++) {
        bad |= wc(argv[i]);
    }
    return bad;
}
