/* =============================================================================
 * mmap.c — mmap 的測試：檔案、一塊空的記憶體、父子共用（Step 35）
 * =============================================================================
 *  看三個數字（sysinfo）：空頁框、答應了還沒配的頁、從檔案系統讀了幾個磁區。
 *  kernel 跑它的時候，每讀一個磁區就讓別人先跑：「讀硬碟的時候會睡」的每一個空隙都會走到。
 *  給了參數就什麼都不做、馬上結束：拿來看「跑起來要讀幾個磁區」。結束碼 0 = 全部和預期一樣。
 * ========================================================================== */
#include "ulib.h"

#define PAGE 4096
#define SIZE 9000                               /* 檔案：兩頁多一點 */

static struct sysinfo was, now;
static char back[SIZE];
static char bss[300 * 1024];                    /* 75 頁：以前一個程式最多 64 頁，載不進來 */
static const volatile char table[2 * PAGE] = { 1 };   /* 唯讀的兩頁：不碰就不該讀（volatile：不然編譯器直接算出答案，整個表都不見）*/
static int ok = 1;

static void check(int good) { ok &= good; }
static void mark(void) { sysinfo(&was); }
static int frames(void) { sysinfo(&now); return (int)(was.free_frames - now.free_frames); }
static int sectors(void) { return (int)(now.disk_reads - was.disk_reads); }   /* 先呼叫 frames */

static char byte(int i) { return (char)(i % 251 + 1); }                       /* 檔案的第 i 個 byte；不會是 0 */

static int same(const char *p, int from, int n) {
    for (int i = 0; i < n; i++) if (p[i] != byte(from + i)) return 0;
    return 1;
}

static int zeros(const char *p, int n) {
    for (int i = 0; i < n; i++) if (p[i]) return 0;
    return 1;
}

/* 兩個行程一起加同一個變數。C 的 += 是「讀、加、寫」三步：兩顆 CPU 同時做會掉（Step 42 之後）。
 * 有 lock 前綴，這一條指令做完之前別顆碰不到那個位址 */
static void add(volatile int *to, int n) {
    __asm__ volatile ("lock addl %1, %0" : "+m"(*to) : "r"(n));
}

/* 每個人來報到一次（*here 加一），到齊 all 個才走 */
static void together(volatile int *here, int all) {
    add(here, 1);
    while (*here < all) yield();
}

static int code_of(int pid) {
    int code = -99;
    wait(pid, &code);
    return code;
}

/* 跑一個 MMAP.ELF、什麼都不做：讀了幾個磁區，扣掉「找到這個檔案」要讀的（用 open 量）*/
static int load_cost(int *file_sectors) {
    struct dirent d;
    char *args[] = { "mmap", "x", 0 };
    for (int i = 0; readdir("/", i, &d) == 1; i++) {
        if (d.name[0] == 'M' && d.name[1] == 'M') *file_sectors = (int)(d.size + 511) / 512;
    }
    mark();
    close(open("/mmap.elf"));
    frames();
    int find = sectors();
    mark();
    int code = code_of(spawnv("/mmap.elf", args));
    frames();
    check(code == 5);
    return sectors() - find;
}

int main(int argc, char **argv) {
    (void)argv;
    if (argc > 1) return 5;
    int pid = fork();                           /* 還沒讀進來的 text，子行程自己去讀 */
    if (pid == 0) return table[PAGE + 5] ? 7 : 6;
    int c = code_of(pid);
    touch_all();
    int whole = 0, cost = load_cost(&whole);
    puts("mmap: started a program: read "); puts(cost > 0 && cost <= whole - 8 ? "only the pages it touched" : "THE WHOLE FILE");
    int z = zeros(bss, sizeof bss) && table[0] == 1 && table[PAGE] == 0;
    puts("; its 300 KB .bss is "); puts(z ? "all 0\n" : "NOT 0\n");
    check(cost > 0 && cost <= whole - 8 && z && c == 6);

    /* 一塊空的記憶體 */
    char *a = (char *)mmap(-1, 10 * PAGE, 0);
    if ((int)a < 0) { puts("mmap: mmap = "); putd((int)a); puts("\n"); return 1; }
    a[0] = 'a';                                 /* 這一區的 page table 也在這裡配好，下面量到的就只有資料頁 */
    mark();
    a[PAGE] = 'a';
    int f = frames(), empty = zeros(a + 1, PAGE - 1) && zeros(a + 2 * PAGE, PAGE);
    puts("mmap: 10 empty pages at "); puts((int)a == 0x50000000 ? "0x50000000" : "the WRONG address");
    puts(": wrote to one, "); putd(f); puts(" frame taken; the rest "); puts(empty ? "reads as 0\n" : "is NOT 0\n");
    check((int)a == 0x50000000 && f == 1 && empty);

    /* 檔案 */
    for (int i = 0; i < SIZE; i++) back[i] = byte(i);
    int fd = creat("big.tmp"), w = write(fd, back, SIZE);
    close(fd);
    fd = open("big.tmp");
    mark();
    char *m = (char *)mmap(fd, 3 * PAGE, 0);
    f = frames();
    int s = sectors();                          /* 目錄項重讀一次：不超過 1 */
    puts("mmap: a file of "); putd(w); puts(" bytes: "); putd(f); puts(s <= 1 ? " frames taken, nothing read" : " frames taken, ALREADY READ");
    check((int)m > 0 && w == SIZE && f == 0 && s <= 1);
    if ((int)m < 0) return 1;
    mark();
    int right = m[5000] == byte(5000);
    f = frames();
    s = sectors();
    puts("; one byte of it: "); putd(f); puts(" frame, "); putd(s); puts(" sectors\n");
    check(right && f == 1 && s == 8);

    for (int i = 0; i < SIZE; i++) back[i] = 0;
    int n = read(fd, back, SIZE), eq = n == SIZE;
    for (int i = 0; i < SIZE; i++) eq &= back[i] == m[i];
    int tail = zeros(m + SIZE, 3 * PAGE - SIZE);
    close(fd);
    int busy = unlink("big.tmp");
    puts("mmap: "); puts(eq && same(m, 0, SIZE) ? "same as read()" : "NOT the same as read()"); puts(tail ? ", 0 after the end" : ", GARBAGE after the end");
    puts("; fd closed, unlink = "); putd(busy); puts("\n");
    check(eq && tail && busy == -EBUSY);

    m[0] = '!';
    fd = open("big.tmp");
    read(fd, back, 1);
    puts("mmap: wrote to the mapping: the file "); puts(back[0] == byte(0) ? "did not change\n" : "CHANGED\n");
    check(back[0] == byte(0) && m[0] == '!');

    /* read 的目的地是還沒讀進來的檔案頁：kernel 抄過去之前要先讀硬碟 */
    char *q = (char *)mmap(fd, 3 * PAGE, 0);
    n = read(fd, q + 10, 4200);                 /* fd 已經讀過 1 個 byte */
    int into = q[9] == byte(9) && same(q + 10, 1, 4200) && same(q + 4210, 4210, SIZE - 4210);
    puts("mmap: read() into pages still on the disk = "); putd(n); puts(into ? ", the bytes around it are the file's\n" : ", WRONG\n");
    check(n == 4200 && into);
    int fd2 = creat("small.tmp");
    char *q2 = (char *)mmap(fd, 3 * PAGE, 0);
    n = write(fd2, q2 + PAGE - 50, 100);        /* write 的來源也是 */
    close(fd2);
    fd2 = open("small.tmp");
    read(fd2, back, 100);
    close(fd2);
    unlink("small.tmp");
    puts("mmap: write() from pages still on the disk = "); putd(n); puts(same(back, PAGE - 50, 100) ? "\n" : ", WRONG\n");
    check(n == 100 && same(back, PAGE - 50, 100));

    /* 共用與私有 */
    mark();
    volatile int *sh = (volatile int *)mmap(-1, 2 * PAGE, MAP_SHARED);
    f = frames();
    if ((pid = fork()) == 0) {
        sh[0] = 42;
        sh[PAGE / 4] = 43;
        a[0] = 'c';
        m[0] = 'c';
        return 0;
    }
    c = code_of(pid);
    puts("mmap: shared memory: "); putd(f); puts(" frames at once; a child wrote "); putd(sh[0]); puts(" and "); putd(sh[PAGE / 4]);
    puts(a[0] == 'a' && m[0] == '!' ? ", its private pages are not seen here\n" : ", its PRIVATE pages are seen here\n");
    check(f == 2 && c == 0 && sh[0] == 42 && sh[PAGE / 4] == 43 && a[0] == 'a' && m[0] == '!');

    /* 兩個子行程同時從一條 pipe 讀，讀進還在硬碟上的頁：每個 byte 剛好給一個人，兩邊讀進來的頁也都要對。
     * together：大家都準備好了才一起開始，不然先跑的那一個整段做完，另一個才醒 */
    int p[2], kid[3];
    sh[0] = sh[1] = sh[2] = 0;
    pipe(p);
    for (int i = 0; i < 512; i++) back[i] = byte(i);
    write(p[1], back, 512);
    for (int k = 0; k < 2; k++) {
        if ((kid[k] = fork()) == 0) {
            char *d = (char *)mmap(fd, 3 * PAGE, 0);
            int good = d[0] == byte(0);             /* 第一頁先進來：kernel 一開始就會看它，睡在那裡什麼都測不到 */
            close(p[1]);
            together(sh + 2, 2);
            for (int i = 0; k == 0 && i < 3; i++) yield();   /* 晚一點：另一個那一頁已經讀到一半 */
            for (int i = 0; ; i++) {
                char *to = d + (i % 2 + 1) * PAGE - 50;     /* 跨兩頁：抄到一半才碰到第二頁 */
                if ((n = read(p[0], to, 100)) <= 0) break;
                for (int j = 0; j < n; j++) { add(sh, to[j] & 255); add(sh + 1, 1); }
                good &= same(d, 0, PAGE - 50) && same(d + PAGE + 50, PAGE + 50, PAGE - 100);
            }
            return good ? 0 : 1;
        }
    }
    close(p[1]);
    close(p[0]);
    int c1 = code_of(kid[0]), c2 = code_of(kid[1]), sum = 0;
    for (int i = 0; i < 512; i++) sum += byte(i) & 255;
    puts("mmap: two readers of one pipe got "); putd(sh[1]); puts(sh[0] == sum ? " bytes, each one once" : " bytes, some of them TWICE");
    puts(c1 == 0 && c2 == 0 ? "\n" : "; the pages they read into are WRONG\n");
    check(sh[1] == 512 && sh[0] == sum && c1 == 0 && c2 == 0);

    /* 反過來：兩個子行程同時寫，各自的 100 個 byte 要連在一起 */
    sh[0] = 0;
    pipe(p);
    for (int k = 0; k < 2; k++) {
        if ((kid[k] = fork()) == 0) {
            char *from = (char *)mmap(fd, 3 * PAGE, 0) + (k + 1) * PAGE - 50;
            from[-1] = 0;                           /* 理由同上：第一頁先進來 */
            together(sh, 2);
            int put = write(p[1], from, 100), log = append("rec.tmp");
            from = (char *)mmap(fd, 3 * PAGE, 0) + (k + 1) * PAGE - 512;   /* kernel 抄第二段的時候要讀硬碟、會換人 */
            return put == 100 && write(log, from, 1000) == 1000 ? 0 : 1;
        }
    }
    code_of(kid[0]);
    code_of(kid[1]);
    n = read(p[0], back, 512);
    close(p[0]);
    close(p[1]);
    int one = back[0] == byte(PAGE - 50) ? 0 : 1;   /* 誰先都可以 */
    int whole2 = n == 200 && same(back, (one + 1) * PAGE - 50, 100) && same(back + 100, (2 - one) * PAGE - 50, 100);
    puts("mmap: two writers into one pipe: "); putd(n); puts(whole2 ? " bytes, both in one piece\n" : " bytes, MIXED UP\n");
    check(whole2);

    /* Step 37：順便各接 1000 bytes 在同一個檔案後面。放在這裡是因為 kernel 跑這支程式時，每讀一個磁區就換別人 */
    int log = open("rec.tmp");
    n = read(log, back, 2000);
    one = back[0] == byte(PAGE - 512) ? 0 : 1;
    int cut = n != 2000 || !same(back, (one + 1) * PAGE - 512, 1000) || !same(back + 1000, (2 - one) * PAGE - 512, 1000);
    close(log);
    unlink("rec.tmp");
    puts("mmap: two processes append 1000 bytes: "); putd(n); puts(cut ? " bytes, one CUT IN TWO\n" : " bytes, both in one piece\n");
    check(!cut);

    /* 兩個子行程從同一個 fd 讀：一次 read 是連續的一段。第三個只碰一頁檔案：
     * 讀的人抄到一半，要等它把那一頁讀完，位移還沒往前推的時候就輪到另一個人 */
    close(fd);
    fd = open("big.tmp");
    sh[0] = 0;
    for (int k = 0; k < 3; k++) {
        if ((kid[k] = fork()) == 0) {
            char *d = (char *)mmap(fd, 3 * PAGE, 0) + PAGE - 1000;
            together(sh, k == 2 ? 3 : 4);       /* 最後建的那一個先開始讀，另外兩個這時才跟上 */
            if (k == 0) return d[0] == byte(PAGE - 1000) ? 0 : 1;
            if (k == 2) add(sh, 1);
            n = read(fd, d, 2000);
            int from = d[0] == byte(0) ? 0 : 2000;
            return n == 2000 && same(d, from, 2000) ? from / 1000 + 1 : 9;
        }
    }
    c = code_of(kid[0]);
    c1 = code_of(kid[1]);
    c2 = code_of(kid[2]);
    puts("mmap: two processes read the same fd: "); puts(c == 0 && c1 + c2 == 4 && c1 != c2 ? "one half each, nothing mixed\n" : "MIXED UP\n");
    check(c == 0 && c1 + c2 == 4 && c1 != c2);
    close(fd);

    /* 拿掉 */
    mark();
    a[0] = a[PAGE] = 'a';                       /* 現在還在 TLB 裡 */
    int u = munmap((int)a);                     /* 碰過 3 頁 */
    f = frames();
    char *a2 = (char *)mmap(-1, PAGE, 0);       /* 同一個位址：TLB 沒清的話，看得到上一塊的內容 */
    int fresh = zeros(a2, PAGE);
    int again = munmap((int)a2);
    if ((pid = fork()) == 0) return *(volatile char *)a2;
    c = code_of(pid);
    puts("mmap: munmap = "); putd(u); puts(": "); putd(-f); puts(" frames back, the same address "); puts(a2 == a && fresh ? "reads as 0 next time" : "still has the OLD bytes");
    puts("; touched after munmap: exit code "); putd(c); puts("\n");
    check(u == 0 && f == -3 && a2 == a && fresh && again == 0 && c == -1);

    int e1 = mmap(-1, 0, 0), e2 = mmap(7, PAGE, 0), e3 = mmap(1, PAGE, 0), e4 = mmap(-1, 0x20000000, 0), e5 = munmap((int)m + PAGE);
    fd = open("big.tmp");
    int e6 = mmap(fd, PAGE, MAP_SHARED);
    close(fd);
    puts("mmap: length 0: "); putd(e1); puts(", no such fd: "); putd(e2); puts(", the console: "); putd(e3); puts(", 512 MB: "); putd(e4);
    puts(", a shared file: "); putd(e6); puts(", munmap of the middle: "); putd(e5); puts("\n");
    check(e1 == -EINVAL && e2 == -EBADF && e3 == -EINVAL && e4 == -ENOMEM && e5 == -EINVAL && e6 == -EINVAL);

    int more = 0;
    while (mmap(-1, PAGE, 0) > 0) more++;       /* 這些和 sh 都留給 kernel 收 */
    int self = unlink("/mmap.elf");
    u = munmap((int)m) | munmap((int)q) | munmap((int)q2);
    int gone = unlink("big.tmp");
    puts("mmap: "); putd(more); puts(" more, then no room in the table; unlink a running program = "); putd(self);
    puts("; unlink the file after munmap = "); putd(gone); puts("\n");
    check(more == 20 && self == -EBUSY && u == 0 && gone == 0);

    /* 答應了就一定給得出來：連放 page table 的頁框也要算。一次要走 kernel 肯給的全部，每 4 MB 就要一張 page table。
     * 可以說好、可以說不夠，不可以說好了又給不出來（256 MB 的機器才試得出來：tests/big.expect）*/
    int codes[2];
    for (int k = 0; k < 2; k++) {
        if ((pid = fork()) == 0) {
            sysinfo(&now);
            int len = (int)(now.free_frames + now.swap_pages - now.swap_used - now.promised - 32 - k * 100) * PAGE;   /* 32：kernel 自己留的 */
            char *all = (char *)mmap(-1, len, 0);
            if ((int)all < 0) return -(int)all;
            for (int at = 0; at < len; at += 1 << 22) all[at] = 1;
            return 0;
        }
        codes[k] = code_of(pid);
    }
    puts("mmap: all the memory there is: "); puts(codes[0] < 0 ? "PROMISED, but not there" : "no promise was broken"); puts(", 100 pages less: "); putd(codes[1]); puts("\n");
    check((codes[0] == 0 || codes[0] == ENOMEM) && codes[1] == 0);

    /* 執行中的程式檔不能改；行程一結束（還沒有人 wait）檔案就放開了 */
    fd = open("/mmap.elf");
    int text = write(fd, "x", 1);
    close(fd);
    fd = open("/hello.elf");                     /* 開機時跑過、早就結束了 */
    int idle = write(fd, "\177ELF", 4);         /* 一樣的內容 */
    close(fd);
    fd = creat("small.tmp");
    write(fd, "x", 1);
    if ((pid = fork()) == 0) return mmap(fd, 1, 0) > 0 ? 0 : 1;
    close(fd);
    sleep(50);
    gone = unlink("small.tmp");
    c = code_of(pid);
    puts("mmap: write to a running program = "); putd(text); puts(", to one that has ended = "); putd(idle); puts("; unlink after the child that mapped it ended = "); putd(gone); puts("\n");
    check(text == -EBUSY && idle == 4 && gone == 0 && c == 0);
    int notes = open("/notes.txt");
    mmap(notes, 1600, 0);                       /* 結束時還有檔案映射、fd 也開著 */
    return ok ? 0 : 1;
}
