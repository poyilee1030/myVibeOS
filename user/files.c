/* =============================================================================
 * files.c — 檔案的 system call：open、read、close（Step 19）
 * =============================================================================
 *  用 100 bytes 的緩衝區把 NOTES.TXT 一段一段讀完，再試各種錯誤：沒有的檔案、太長的名字、
 *  指到 kernel 的檔名、沒開的 fd、讀進唯讀的頁、fd 表滿了、關兩次。
 *  最後故意不 close 就結束：開著的 fd 由 kernel 關（kernel 那邊檢查 heap 有沒有回到原本的樣子）。
 * ========================================================================== */
#include "ulib.h"

static char buf[100];                 /* .bss：可寫 */

static void more(const char *what, int v) {  /* 接在同一行後面："<what><v>\n" */
    puts(what);
    putd(v);
    puts("\n");
}

static void say(const char *what, int v) {   /* 新的一行："files: <what><v>\n" */
    puts("files: ");
    more(what, v);
}

int main(void) {
    int fd = open("/notes.txt");
    say("open(\"notes.txt\") = ", fd);

    /* 每次讀 100 bytes，讀到 0 為止；記下最後一行 */
    int reads = 0, total = 0, n;
    char last[64];
    int ll = 0, at_start = 1;
    while ((n = read(fd, buf, sizeof buf)) > 0) {
        reads++;
        total += n;
        for (int i = 0; i < n; i++) {
            if (at_start) ll = 0;          /* 新的一行：重新記 */
            at_start = buf[i] == '\n';
            if (!at_start && ll < (int)sizeof last - 1) last[ll++] = buf[i];
        }
    }
    last[ll] = 0;
    puts("files: read 100 bytes at a time: ");
    putd(reads);
    puts(" reads, ");
    putd(total);
    puts(" bytes, then ");
    putd(n);
    puts(" at the end of the file\nfiles: last line \"");
    puts(last);
    puts("\"\n");

    say("open(\"nosuch.txt\") = ", open("nosuch.txt"));
    say("open(\"averylongname.txt\") = ", open("averylongname.txt"));
    say("open(kernel address) = ", open((const char *)0x00100000));
    say("read(7, buf, 10) = ", read(7, buf, 10));

    int fd2 = open("/readme.txt");
    puts("files: open(\"readme.txt\") = ");
    putd(fd2);
    more(", read into the read-only text page = ", read(fd2, (char *)0x40000000, 10));

    int more_fds = 0, high = 0, now;
    while ((now = open("/notes.txt")) >= 0) {
        more_fds++;
        high = now;
    }
    puts("files: open more: ");
    putd(more_fds);
    puts(", up to fd ");
    putd(high);
    more(", then ", now);

    puts("files: close(3) = ");
    putd(close(fd));
    more(", close(3) again = ", close(fd));
    say("open(\"readme.txt\") = ", open("/readme.txt"));

    const char *err = "files: this line went to fd 2 (stderr)\n";
    say("write(2, ...) = ", write(2, err, strlen(err)));
    say("read(3, kernel address, 0) = ", read(3, (char *)0x00100000, 0));
    return 0;                          /* fd 3–7 都還開著：交給 kernel 關 */
}
