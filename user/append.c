/* =============================================================================
 * append.c — 接在檔尾寫（O_APPEND）與移動位移（lseek）的測試（Step 37）
 * =============================================================================
 *  tests/files.keys 在 shell 裡跑它。每一項印一行，結束碼 0 = 全部和預期一樣。
 * ========================================================================== */
#include "ulib.h"

#define LINES 100
#define WIDE  24                                /* 一行多長，含換行 */

static char all[2 * LINES * WIDE + 1], out[1200], back[1200];
static int ok = 1;

static void check(int good) { ok &= good; }

static int code_of(int pid) {
    int code = -99;
    wait(pid, &code);
    return code;
}

/* 整個檔案讀進 buf，回傳長度 */
static int whole(const char *name, char *buf, int max) {
    int fd = open(name), n = read(fd, buf, max);
    close(fd);
    return n;
}

static int same(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0;
    return 1;
}

/* 一行：誰、第幾行，後面填滿 */
static void make_line(char *s, char who, int i) {
    for (int k = 0; k < WIDE - 1; k++) s[k] = who;
    s[1] = (char)('0' + i / 100);
    s[2] = (char)('0' + i / 10 % 10);
    s[3] = (char)('0' + i % 10);
    s[WIDE - 1] = '\n';
}

/* 兩個人各寫 100 行：一共幾行是完整的；每個人的行要照順序 */
static int good_lines(int n) {
    char want[WIDE];
    int next[2] = { 0, 0 };
    for (int at = 0; at + WIDE <= n; at += WIDE) {
        int who = all[at] == 'b';
        make_line(want, who ? 'b' : 'a', next[who]);
        if (!same(all + at, want, WIDE)) return next[0] + next[1];
        next[who]++;
    }
    return next[0] + next[1];
}

static int writer(int fd, char who) {
    char s[WIDE];
    for (int i = 0; i < LINES; i++) {
        make_line(s, who, i);
        if (write(fd, s, WIDE) != WIDE) return 1;
        yield();                                /* 換另一個人寫 */
    }
    return 0;
}

int main(void) {
    /* 開檔的三個旗標是三件事 */
    unlink("a.tmp");
    int none = open("a.tmp"), fd = append("a.tmp"), w = write(fd, "one\n", 4);
    close(fd);
    fd = append("a.tmp");
    w += write(fd, "two\n", 4);
    int there = open("a.tmp"), busy = creat("a.tmp"), keep = syscall3(SYS_OPEN, (long)"a.tmp", O_CREATE, 0);
    int n = read(there, back, 100), e = syscall3(SYS_OPEN, (long)"a.tmp", 64, 0);
    puts("append: no such file "); putd(none); puts("; created, then opened again: "); putd(n); puts(" bytes, wrote "); putd(w);
    puts("; while it is open: creat "); putd(busy); puts(", O_CREATE alone "); putd(keep > 0); puts("; an unknown flag "); putd(e); puts("\n");
    check(none == -ENOENT && w == 8 && n == 8 && same(back, "one\ntwo\n", 8) && busy == -EBUSY && keep > 0 && e == -EINVAL);

    /* 每次 write 都看現在的檔尾，不是開檔時的 */
    int other = append("a.tmp");
    write(fd, "3", 1);
    write(other, "4", 1);
    write(fd, "5", 1);
    int longer = lseek(there, 0, SEEK_END);     /* 開檔時是 4 bytes，別的 fd 把它寫長了 */
    int back0 = lseek(fd, 0, SEEK_SET);
    write(fd, "6", 1);
    int end = lseek(fd, 0, SEEK_CUR);
    n = whole("a.tmp", back, 100);
    back[n > 0 ? n : 0] = 0;
    puts("append: two of them, taking turns, one moved to the start: \""); puts(n > 8 ? back + 8 : "?"); puts("\", offset "); putd(end); puts("; another fd saw the end at "); putd(longer); puts("\n");
    check(longer == 11 && back0 == 0 && n == 12 && same(back + 8, "3456", 4) && end == 12);
    close(fd);
    close(other);
    close(there);
    close(keep);

    /* 兩個行程，各開各的，各接 100 行 */
    unlink("a.tmp");
    int pid = fork();
    if (pid == 0) return writer(append("a.tmp"), 'b');
    fd = append("a.tmp");
    int c = writer(fd, 'a') | code_of(pid);
    close(fd);
    n = whole("a.tmp", all, sizeof all);
    int good = good_lines(n);
    puts("append: two processes, 100 lines each: "); putd(good); puts(" good lines in "); putd(n); puts(" bytes\n");
    check(c == 0 && n == 2 * LINES * WIDE && good == 2 * LINES);

    /* fork 之後共用一個開檔物件：位移也是同一個，不用 O_APPEND 也不會蓋掉 */
    fd = creat("b.tmp");
    if ((pid = fork()) == 0) return writer(fd, 'b');
    c = writer(fd, 'a') | code_of(pid);
    close(fd);
    n = whole("b.tmp", all, sizeof all);
    good = good_lines(n);
    puts("append: parent and child share one offset: "); putd(good); puts(" good lines\n");
    check(c == 0 && n == 2 * LINES * WIDE && good == 2 * LINES);

    /* lseek：從頭、從目前、從檔尾 */
    fd = open("notes.txt");
    n = read(fd, out, sizeof out);
    int mid = lseek(fd, 700, SEEK_SET), r = read(fd, back, 300);
    int here = lseek(fd, -200, SEEK_CUR), r2 = read(fd, back + 300, 100);
    int size = lseek(fd, 0, SEEK_END), eof = read(fd, back + 400, 1), last = lseek(fd, -13, SEEK_END);
    read(fd, back + 400, 13);
    int right = same(back, out + 700, 300) && same(back + 300, out + 800, 100) && same(back + 400, "end of notes\n", 13);
    puts("lseek: "); putd(mid); puts(", "); putd(here); puts(", end "); putd(size); puts(", "); putd(last); puts(right ? "; read the same bytes\n" : "; DIFFERENT bytes\n");
    check(n == sizeof out && mid == 700 && r == 300 && here == 800 && r2 == 100 && size == 1600 && eof == 0 && last == 1587 && right);

    int past = lseek(fd, 1601, SEEK_SET), before = lseek(fd, -1601, SEEK_END), far = lseek(fd, 0x7FFFFFFF, SEEK_CUR);
    int least = lseek(fd, (int)0x80000000, SEEK_CUR), what = lseek(fd, 0, 3), still = lseek(fd, 0, SEEK_CUR);
    int p[2];
    pipe(p);
    int s = socket(SOCK_UDP, 0);
    puts("lseek: past the end "); putd(past); puts(", before the start "); putd(before); puts(" "); putd(least); puts(", far "); putd(far);
    puts(", from nowhere "); putd(what); puts("; not moved: "); putd(still); puts("\n");
    puts("lseek: a pipe "); putd(lseek(p[0], 0, SEEK_SET)); puts(" "); putd(lseek(p[1], 0, SEEK_END)); puts(", a socket "); putd(lseek(s, 0, SEEK_SET));
    puts(", the console "); putd(lseek(0, 0, SEEK_CUR)); puts(", no such fd "); putd(lseek(9, 0, SEEK_SET)); puts("\n");
    check(past == -EINVAL && before == -EINVAL && far == -EINVAL && least == -EINVAL && what == -EINVAL && still == 1600);
    check(lseek(p[0], 0, SEEK_SET) == -ESPIPE && lseek(p[1], 0, SEEK_END) == -ESPIPE && lseek(s, 0, SEEK_SET) == -ESPIPE);
    check(lseek(0, 0, SEEK_CUR) == -ESPIPE && lseek(9, 0, SEEK_SET) == -EBADF);
    close(p[0]);
    close(p[1]);
    close(s);
    close(fd);

    /* 蓋掉中間：大小不變，前後都不動 */
    for (int i = 0; i < 1200; i++) out[i] = (char)('A' + i % 23);
    fd = creat("b.tmp");
    write(fd, out, 1200);
    lseek(fd, 505, SEEK_SET);
    w = write(fd, "0123456789", 10);            /* 跨過第一個磁區的邊界 */
    for (int i = 0; i < 10; i++) out[505 + i] = (char)('0' + i);
    n = whole("b.tmp", back, sizeof back);
    close(fd);
    puts("lseek: wrote 10 bytes at 505: "); putd(n); puts(same(out, back, 1200) ? " bytes, the rest is the same\n" : " bytes, the rest is DIFFERENT\n");
    check(w == 10 && n == 1200 && same(out, back, 1200));

    /* 剛好一個磁區，再接 */
    fd = creat("b.tmp");
    write(fd, out, 512);
    close(fd);
    fd = append("b.tmp");
    w = write(fd, out + 512, 1);
    close(fd);
    n = whole("b.tmp", back, sizeof back);
    puts("append: 512 bytes and one more: "); putd(n); puts(same(out, back, 513) ? ", all of them right\n" : ", WRONG\n");
    check(w == 1 && n == 513 && same(out, back, 513));

    /* 兩個檔案輪流變長：它們的 cluster 在 FAT 裡是隔壁，兩項共用一個 byte */
    int one = creat("a.tmp"), two = creat("b.tmp");
    for (int i = 0; i < 1200; i += 100) {
        write(one, out + i, 100);
        write(two, out + (1100 - i), 100);
    }
    close(one);
    close(two);
    n = whole("a.tmp", back, sizeof back);
    int first = n == 1200 && same(out, back, 1200), second = whole("b.tmp", back, sizeof back) == 1200;
    for (int i = 0; i < 1200; i += 100) second &= same(back + i, out + (1100 - i), 100);
    puts("append: two files growing in turn: "); puts(first ? "the first is whole, " : "the first is BROKEN, "); puts(second ? "the second too\n" : "the second is BROKEN\n");
    check(first && second);

    /* 一直接到硬碟滿：說得出滿了，已經寫的都還在；刪掉之後又寫得下 */
    fd = creat("a.tmp");
    int full, sectors = 0, wrong = 0;
    while (out[0] = (char)sectors, out[1] = (char)(sectors >> 8), (full = write(fd, out, 512)) == 512) sectors++;
    int none_left = append("b.tmp"), more = write(none_left, "x", 1);      /* b.tmp 有 1200 bytes：最後一個磁區還有空位 */
    lseek(none_left, 0, SEEK_SET);
    int fresh = creat("c.tmp"), first_byte = write(fresh, "x", 1);         /* 建得起來，一個 byte 都放不下 */
    lseek(fd, 0, SEEK_SET);
    for (int i = 0; i < sectors; i++) {
        n = read(fd, back, 512);
        wrong += n != 512 || back[0] != (char)i || back[1] != (char)(i >> 8) || !same(back + 2, out + 2, 510);
    }
    puts("append: until the disk is full: "); putd(sectors > 100); puts(", then "); putd(full); puts(", "); putd(wrong); puts(" sectors wrong; into a half empty sector ");
    putd(more); puts(", into a new file "); putd(first_byte);
    close(fd);
    close(fresh);
    close(none_left);
    unlink("a.tmp");
    fd = append("c.tmp");
    w = write(fd, "x", 1);
    close(fd);
    puts("; after unlink "); putd(w); puts("\n");
    check(sectors > 100 && full == -ENOSPC && wrong == 0 && more == 1 && first_byte == -ENOSPC && w == 1);

    int gone = unlink("b.tmp") | unlink("c.tmp");
    check(gone == 0);
    puts(ok ? "append: all good\n" : "append: something is WRONG\n");
    return ok ? 0 : 1;
}
