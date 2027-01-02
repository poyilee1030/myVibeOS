/* =============================================================================
 * dirs.c — 子目錄與路徑的測試（Step 38）
 * =============================================================================
 *  tests/dirs.keys 在 shell 裡跑它。每一項印一行，結束碼 0 = 全部和預期一樣。
 *  dirs where：只回報自己在哪個目錄（結束碼 = 是不是在 /A 裡）。
 * ========================================================================== */
#include "ulib.h"

static char out[700], back[700], cwd[PATH_MAX + 1], junk[512];
static int ok = 1;

static void check(int good) { ok &= good; }

static int same(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void say(const char *what, int v) {
    puts(what);
    putd(v);
}

static int code_of(int pid) {
    int code = -99;
    wait(pid, &code);
    return code;
}

/* 現在在哪裡 */
static const char *here(void) {
    int n = getcwd(cwd, sizeof cwd);
    return n < 0 ? "?" : n == strlen(cwd) ? cwd : "(wrong length)";
}

static int put(const char *path, const char *text) {
    int fd = creat(path), n = fd < 0 ? fd : write(fd, text, strlen(text));
    if (fd >= 0) close(fd);
    return n;
}

/* 檔案的內容和 text 一樣 */
static int holds(const char *path, const char *text) {
    int fd = open(path), n = read(fd, back, sizeof back - 1);
    close(fd);
    back[n > 0 ? n : 0] = 0;
    return fd >= 0 && same(back, text);
}

/* 目錄裡有幾項（含 . 與 ..）；*dirs = 其中幾個是目錄。讀不出來回負數 */
static int count(const char *path, int *dirs) {
    struct dirent d;
    int n = 0, r;
    *dirs = 0;
    while ((r = readdir(path, n, &d)) == 1) {
        *dirs += (int)d.dir;
        n++;
    }
    return r < 0 ? r : n;
}

static void name_of(char *s, int i) {                       /* "many/f07" */
    const char *p = "many/f00";
    int k = 0;
    for (; p[k]; k++) s[k] = p[k];
    s[k] = 0;
    s[k - 2] = (char)('0' + i / 10);
    s[k - 1] = (char)('0' + i % 10);
}

/* 檔案裡現在是什麼；沒有這個檔案是 "-" */
static const char *inside(const char *name) {
    static char buf[32];
    int fd = open(name), n = fd < 0 ? 1 : read(fd, buf, sizeof buf - 1);
    if (fd < 0) buf[0] = '-';
    else        close(fd);
    buf[n < 0 ? 0 : n] = 0;
    return buf;
}

static void fill(const char *name, const char *text) {
    int fd = creat(name);
    write(fd, text, strlen(text));
    close(fd);
}

/* Step 57：換名字。編輯器靠它存檔，所以最重要的是「換掉別人」那一種 */
static void renames(void) {
    mkdir("r");
    fill("r/old.txt", "the old one");
    fill("r/new.tmp", "the new one");
    int a = rename("r/new.tmp", "r/old.txt");
    puts("dirs: rename over a file "); putd(a); puts(": "); puts(inside("r/old.txt")); puts(", "); puts(inside("r/new.tmp"));
    int b = rename("r/old.txt", "r/plain"), c = rename("r/plain", "R/PLAIN");
    puts("; to a new name "); putd(b); puts(": "); puts(inside("r/plain")); puts("; to itself "); putd(c); puts(": "); puts(inside("r/plain")); puts("\n");
    check(a == 0 && b == 0 && c == 0 && inside("r/old.txt")[0] == '-' && inside("r/plain")[4] == 'n');

    fill("r/other", "x");
    mkdir("r/sub");
    int fd = open("r/plain"), e1 = rename("r/plain", "r/p2"), e2 = rename("r/other", "r/plain");
    close(fd);
    int e3 = rename("r/nosuch", "r/p2"), e4 = rename("r/plain", "r/sub/plain"), e5 = rename("r/plain", "r/too.long"), e6 = rename("r/plain", "r/sub"), e7 = rename("r/sub", "r/plain");
    int e8 = rename("r/sub", "r/dir"), e9 = rename("r/.", "r/x"), e10 = rename("/", "r/x"), e11 = rename("r/plain", (char *)0x00100000), e12 = rename("r/plain", "r/p2/");
    say("dirs: rename: open ", e1); say(" ", e2); say(", no such file ", e3); say(", another directory ", e4); say(", a bad name ", e5); say(", onto a directory ", e6); say(", a directory onto a file ", e7);
    say("\ndirs: a directory ", e8); say(", . ", e9); say(", / ", e10); say(", a bad pointer ", e11); say(", a file with a slash after it ", e12); puts("\n");
    check(e1 == -EBUSY && e2 == -EBUSY && e3 == -ENOENT && e4 == -EXDEV && e5 == -EINVAL && e6 == -EISDIR && e7 == -ENOTDIR);
    check(e8 == 0 && e9 == -EINVAL && e10 == -EINVAL && e11 == -EFAULT && e12 == -ENOTDIR && chdir("r/dir/..") == 0);
    chdir("/");

    int n = unlink("r/plain") | unlink("r/other") | rmdir("r/dir") | rmdir("r");
    say("dirs: rename cleaned up ", n); puts("\n");
    check(n == 0);
}

int main(int argc, char **argv) {
    int d, n;
    if (argc > 1 && same(argv[1], "where")) return same(here(), "/A") ? 0 : 1;

    /* 之後配到的 cluster 都是用過、裡面不是 0 的：新的目錄要自己清 */
    for (n = 0; n < 512; n++) junk[n] = 'A';           /* 當成目錄項的話，是一個叫 AAAAAAAA.AAA 的檔案 */
    int fd = creat("junk.tmp");
    for (int i = 0; i < 40; i++) write(fd, junk, 512);
    close(fd);
    unlink("junk.tmp");

    int m1 = mkdir("a"), m2 = mkdir("a/b"), m3 = mkdir("/a/b/c/");
    n = count("a", &d);
    say("dirs: mkdir three levels ", m1); say(" ", m2); say(" ", m3); say("; /A has ", n); say(" entries, ", d); puts(" of them directories\n");
    check(m1 == 0 && m2 == 0 && m3 == 0 && n == 3 && d == 3 && count("a/b/c", &d) == 2);

    int e1 = mkdir("a/b"), e2 = mkdir("notes.txt"), e3 = mkdir("nosuch/x"), e4 = mkdir("notes.txt/x"), e5 = mkdir(""), e6 = mkdir("a/b+c"), e7 = mkdir("a/averylongname"), e8 = mkdir("vibeos");
    say("dirs: mkdir on something that is there ", e1); say(" ", e2); say(", no parent ", e3); say(", under a file ", e4); say(", empty ", e5); say(", bad name ", e6); say(", long name ", e7); say(", the volume label ", e8); puts("\n");
    check(e1 == -EEXIST && e2 == -EEXIST && e3 == -ENOENT && e4 == -ENOTDIR && e5 == -ENOENT && e6 == -EINVAL && e7 == -ENAMETOOLONG && e8 == -EINVAL);

    /* 走路：絕對、相對、.、..、多餘的斜線 */
    for (n = 0; n < 699; n++) out[n] = (char)('a' + n % 26);
    put("a/b/c/deep.txt", out);
    int c1 = chdir("a/b/c");
    puts("dirs: chdir to "); puts(here());
    int r1 = holds("deep.txt", out), r2 = holds("../../../a/./b//c/deep.txt", out), r3 = holds("/A/b/C/DEEP.txt", out);
    int c2 = chdir("../..");
    puts(", then ../.. to "); puts(here());
    int c3 = chdir("../../..");
    puts(", then above the root: "); puts(here());
    say("; the file read by three paths: ", r1 + r2 + r3); puts("\n");
    check(!c1 && !c2 && !c3 && r1 && r2 && r3 && same(here(), "/"));

    int c4 = chdir("notes.txt"), c5 = chdir("nosuch"), c6 = open("notes.txt/"), c7 = open("a/b/nosuch/deep.txt"), c8 = open("a/notes.txt");
    say("dirs: chdir to a file ", c4); say(", to nothing ", c5); say("; open notes.txt/ ", c6); say(", a missing directory ", c7); say(", only in the root ", c8); puts("\n");
    check(c4 == -ENOTDIR && c5 == -ENOENT && c6 == -ENOTDIR && c7 == -ENOENT && c8 == -ENOENT);

    /* 目錄不是檔案 */
    int f1 = open("a"), f2 = creat("a"), f3 = unlink("a"), f4 = creat("a/new/"), f5 = readdir("notes.txt", 0, (struct dirent *)junk), f6 = spawn("a"), f7 = readdir("a", 0, (struct dirent *)0x00100000);
    say("dirs: a directory: open ", f1); say(", creat ", f2); say(", unlink ", f3); say(", creat a/new/ ", f4); say(", run ", f6); say("; readdir of a file ", f5); say(", into the kernel ", f7); puts("\n");
    check(f1 == -EISDIR && f2 == -EISDIR && f3 == -EISDIR && f4 == -EISDIR && f5 == -ENOTDIR && f6 == -EISDIR && f7 == -EFAULT);

    /* 同名、而且在各自的目錄裡都是第 2 項：開著一個，刪另一個 */
    mkdir("d1");
    mkdir("d2");
    put("d1/x.txt", "one");
    put("d2/x.txt", "two");
    fd = open("d1/x.txt");
    int two = holds("d2/x.txt", "two"), u2 = unlink("d2/x.txt"), u1 = unlink("/d1/x.txt"), t1 = creat("d1/x.txt"), one = holds("d1/x.txt", "one");
    close(fd);
    int u3 = unlink("d1/x.txt");
    say("dirs: two files called x.txt: ", one + two); say(" right; one is open: unlink the other ", u2); say(", itself ", u1); say(", creat ", t1); say(", closed ", u3); puts("\n");
    check(one && two && u2 == 0 && u1 == -EBUSY && t1 == -EBUSY && u3 == 0);

    /* 刪目錄：只能刪空的 */
    int g1 = rmdir("a"), g2 = rmdir("notes.txt"), g3 = rmdir("nosuch"), g4 = rmdir("/"), g5 = rmdir("a/b/c/."), g6 = rmdir("a/b/.."), g7 = rmdir("d1") | rmdir("d2/");
    say("dirs: rmdir: not empty ", g1); say(", a file ", g2); say(", nothing ", g3); say(", the root ", g4); say(", . ", g5); say(", .. ", g6); say("; two empty ones ", g7); say(", again ", rmdir("d1")); puts("\n");
    check(g1 == -ENOTEMPTY && g2 == -ENOTDIR && g3 == -ENOENT && g4 == -EBUSY && g5 == -EINVAL && g6 == -EINVAL && g7 == 0 && rmdir("d1") == -ENOENT);

    /* 目前的目錄是行程自己的：fork、spawn 會繼承，子行程換了不影響父行程 */
    char *args[] = { "dirs", "where", 0 };
    chdir("a");
    int w = code_of(spawnv("../dirs.elf", args));
    int pid = fork();
    if (pid == 0) {
        int in = same(here(), "/A");
        exit(chdir("b") == 0 && in && same(here(), "/A/B") ? 7 : 8);
    }
    int c = code_of(pid);
    puts("dirs: a child starts in the same place: "); puts(w == 0 && c == 7 ? "yes" : "NO"); puts("; it moved, the parent is still in "); puts(here()); puts("\n");
    check(w == 0 && c == 7 && same(here(), "/A"));
    chdir("/");

    /* 有人在裡面的目錄不能刪 */
    int p[2], q[2];
    mkdir("d3");
    pipe(p);
    pipe(q);
    pid = fork();
    if (pid == 0) {
        chdir("d3");
        write(q[1], "x", 1);
        close(p[1]);
        read(p[0], junk, 1);                               /* 等父行程關掉寫端 */
        exit(put("late.txt", "x") == 1 ? 0 : 1);
    }
    read(q[0], junk, 1);
    int h1 = rmdir("d3");
    close(p[0]); close(p[1]); close(q[0]); close(q[1]);
    c = code_of(pid);
    int h2 = unlink("d3/late.txt");
    pid = fork();
    if (pid == 0) exit(chdir("d3"));
    sleep(200);                                            /* 結束了、還沒有人收：它已經不在裡面 */
    int h3 = rmdir("d3"), h4 = code_of(pid);
    say("dirs: rmdir where another process is ", h1); say("; it can still create a file there: ", c == 0); say("; after it left ", h2); say("; one that ended there, not waited for yet ", h3); puts("\n");
    check(h1 == -EBUSY && c == 0 && h2 == 0 && h3 == 0 && h4 == 0);

    /* 超過 16 項：目錄要第二個 cluster */
    char name[16];
    int wrong = 0;
    mkdir("many");
    for (int i = 0; i < 40; i++) {
        name_of(name, i);
        wrong += put(name, name) != 8;
    }
    n = count("many", &d);
    for (int i = 0; i < 40; i++) {
        name_of(name, i);
        wrong += !holds(name, name);
    }
    for (int i = 0; i < 40; i += 2) {
        name_of(name, i);
        wrong += unlink(name) != 0;
    }
    int half = count("many", &d);
    for (int i = 0; i < 40; i += 2) {                       /* 刪掉的那幾格要再拿來用 */
        name_of(name, i);
        wrong += put(name, name) != 8;
    }
    int full = count("many", &d);
    for (int i = 0; i < 40; i++) {
        name_of(name, i);
        wrong += unlink(name) != 0;
    }
    int r = rmdir("many");
    say("dirs: 40 files in one directory: ", n); say(" entries, ", half); say(" after deleting half, ", full); say(" again; ", wrong); say(" wrong; rmdir ", r); puts("\n");
    check(n == 42 && half == 22 && full == 42 && wrong == 0 && r == 0);

    /* 硬碟滿了：目錄剛好裝滿一個 cluster，再加一項要配新的 */
    mkdir("many");
    for (int i = 0; i < 14; i++) {
        name_of(name, i);
        put(name, "");
    }
    put("last.tmp", "x");                                  /* 等一下空出這一個 cluster */
    fd = creat("junk.tmp");
    while (write(fd, junk, 512) == 512) ;
    int s1 = mkdir("d4"), s2 = creat("many/f14");
    unlink("last.tmp");
    int s3 = mkdir("many/f14"), s4 = put("last.tmp", "x");  /* 新目錄拿到最後一個 cluster，上一層卻長不大：要還回去 */
    unlink("last.tmp");
    int s5 = mkdir("d4"), s6 = rmdir("d4");
    close(fd);
    unlink("junk.tmp");
    for (int i = 0; i < 14; i++) {
        name_of(name, i);
        unlink(name);
    }
    int s7 = rmdir("many");
    say("dirs: disk full: mkdir ", s1); say(", a file in a full directory ", s2); say("; one cluster left: mkdir there ", s3); say(", a file ", s4); say(", mkdir ", s5); say(" ", s6); say(" ", s7); puts("\n");
    check(s1 == -ENOSPC && s2 == -ENOSPC && s3 == -ENOSPC && s4 == 1 && s5 == 0 && s6 == 0 && s7 == 0);

    /* 路徑比 64 個字長：走得進去、走得出來，只是叫不出名字 */
    int deep = 0;
    char *step = "level000";
    char lv[9];
    for (int i = 0; i < 9; i++) lv[i] = step[i];
    for (int i = 0; i < 8; i++) {
        lv[7] = (char)('0' + i);
        deep += mkdir(lv) == 0 && chdir(lv) == 0;
    }
    int k1 = getcwd(cwd, sizeof cwd);
    for (int i = 7; i >= 0; i--) {
        lv[7] = (char)('0' + i);
        deep += chdir("..") == 0 && rmdir(lv) == 0;
    }
    chdir("a/b");
    int k2 = getcwd(cwd, 4), k3 = getcwd(cwd, 5), k4 = getcwd((char *)0x00100000, 64);
    chdir("/");
    int k5 = chdir("/a/b/c/../../../a/b/c/../../../a/b/c/../../../a/b/c/../../../a/b"), k6 = chdir("/a/b/c/../../../a/b/c/../../../a/b/c/../../../a/b/c/../../../a/b/");
    puts(k5 == 0 ? here() : "?");
    say(" is 64 characters away, 65 is ", k6); say("; 8 levels deep: ", deep); say(" of 16, getcwd ", k1); say("; a buffer of 4 for /A/B ", k2); say(", of 5 ", k3); say(", in the kernel ", k4); puts("\n");
    check(deep == 16 && k1 == -ERANGE && k2 == -ERANGE && k3 == 4 && k4 == -EFAULT && k5 == 0 && k6 == -ENAMETOOLONG);
    chdir("/");

    n = unlink("a/b/c/deep.txt") | rmdir("a/b/c") | rmdir("a/b") | rmdir("a");
    say("dirs: cleaned up ", n); puts("\n");
    check(n == 0);
    renames();
    puts(ok ? "dirs: all good\n" : "dirs: SOMETHING IS WRONG\n");
    return !ok;
}
