/* =============================================================================
 * wfile.c — Step 23：在 ring 3 寫檔案
 * =============================================================================
 *  creat 建檔（有就清成 0 bytes）、write 寫進去；同一個檔案開兩個 fd，兩邊都寫；
 *  開著的時候 unlink 與 creat 都被拒絕（-16 EBUSY），關掉之後才刪得掉；
 *  名字不是 8.3、或和卷標同名，不准建（-22 EINVAL）。每一行先組好、一次 write。
 * ========================================================================== */
#include "ulib.h"

static char out[128];
static int len;

static void add(const char *s) {
    while (*s && len < (int)sizeof out - 1) out[len++] = *s++;
}

static void addd(int v) {
    char b[12];
    int i = sizeof b;
    unsigned u = v < 0 ? -(unsigned)v : (unsigned)v;
    do { b[--i] = (char)('0' + u % 10); u /= 10; } while (u);
    if (v < 0) b[--i] = '-';
    while (i < (int)sizeof b) out[len++] = b[i++];
}

static void flush(void) {
    out[len++] = '\n';
    write(1, out, len);
    len = 0;
}

int main(void) {
    int fd = creat("t.txt");
    int fd2 = open("t.txt");
    add("wfile: creat(\"t.txt\") = "); addd(fd); add(", open(\"t.txt\") = "); addd(fd2); flush();

    int w1 = write(fd, "0123456789", 10);
    int w2 = write(fd2, "abcde", 5);          /* fd2 的位移是 0：蓋掉前 5 個 byte */
    add("wfile: write(3, \"0123456789\") = "); addd(w1); add(", then write(4, \"abcde\") = "); addd(w2); flush();

    char buf[32];
    int fd3 = open("t.txt");
    int n = read(fd3, buf, sizeof buf - 1);
    buf[n > 0 ? n : 0] = 0;
    add("wfile: T.TXT now reads \""); add(buf); add("\" ("); addd(n); add(" bytes)"); flush();

    int u1 = unlink("t.txt");
    int c1 = creat("t.txt");
    add("wfile: while it is open: unlink = "); addd(u1); add(", creat = "); addd(c1); flush();

    close(fd);
    close(fd2);
    close(fd3);
    int u2 = unlink("t.txt");
    int o2 = open("t.txt");
    add("wfile: after closing it: unlink = "); addd(u2); add(", open = "); addd(o2); flush();

    add("wfile: creat(\"vibeos\") = "); addd(creat("vibeos"));
    add(" (the volume label), creat(\"bad*.txt\") = "); addd(creat("bad*.txt")); flush();
    return 0;
}
