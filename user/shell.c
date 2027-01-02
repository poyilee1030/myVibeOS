/* =============================================================================
 * shell.c — ring 3 的 shell（Step 21；Step 12 的 kernel/shell.c 搬過來）
 * =============================================================================
 *  和 Step 12 的 shell 做一樣的事：印提示字元、行編輯、切參數、查指令表執行。差別只在它碰不到 kernel：
 *    鍵盤        read(0, …)       有幾個字就拿幾個（Step 20），回顯與 Backspace 由 shell 自己做
 *    畫面        write(1, …)      clear 寫一個 '\f'（換頁），kernel 的 vga_putchar 把它當成清畫面
 *    ls          readdir          目錄的第 i 項；ls docs 看別的目錄（Step 38）
 *    cd、pwd     chdir、getcwd    Step 38：一定是內建的，目前的目錄屬於行程，子行程換了 shell 不會動
 *    mkdir、rmdir  mkdir、rmdir   Step 38
 *    rm          unlink           Step 23
 *    run         spawnv + wait    Step 20（Step 24 起可以帶參數）
 *    其他名字    fork + exec      不在指令表裡就補上 .ELF、從磁碟執行（Step 24；Step 27 起用 fork、exec）。
 *                                 名字裡沒有「/」就到根目錄找（Step 38）
 *    a | b、> 檔名  fork、pipe、dup2、exec   Step 27：每一段一個子行程，在 exec 之前換好 fd 0、1
 *    >> 檔名     open 加 O_APPEND  Step 37：接在後面，不清空
 *    uptime、mem、sleep  sysinfo  tick、空頁框、heap、丟掉的 scancode
 *    ps          ps               task 的快照
 *    kill        kill             送 SIGTERM（Step 28）
 *    Ctrl+C      setpgid、tcsetpgrp   Step 28：每一行指令自己一組、跑的時候當前景；shell 自己接 SIGINT，換一行重來
 *    reboot      reboot
 *  exit 讓 main 回傳，crt0 呼叫 exit；init（pid 0）收到之後再啟動一個新的 shell。
 *
 *  行緩衝區是 .bss 裡的全域陣列：在可寫的 data 段（Step 18 的 loader 只把 text 收成唯讀）。
 * ========================================================================== */
#include "ulib.h"

#define PROMPT    "vibeOS> "
#define LINE_MAX  64     /* 一行最多 64 個字元（和 Step 12 一樣）*/
#define ARGS_MAX  ARG_COUNT_MAX   /* 8：和 kernel 收的上限一樣（Step 24）*/

static char line[LINE_MAX + 1];
/* Step 28：這個 shell 管不管前景。me = 自己的 pid，也是自己那一組的 pgid；0 = 不管：
 *  fork 出來的子行程，或排在別人的管線中間（cat | shell）——那時它和別人同一組，不能把前景搶走 */
static int me;
static volatile int interrupted;          /* 收到過 Ctrl+C（on_interrupt 設）*/

static int str_eq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void putc(char c) {
    emit(&c, 1);
}

/* pad：先印空白，讓接著印的東西佔滿 width 欄 */
static void pad(int len, int width) {
    for (; len < width; len++) {
        putc(' ');
    }
}

static int dec_len(unsigned v) {
    int n = 1;
    while (v >= 10) {
        v /= 10;
        n++;
    }
    return n;
}

/* ---------------------------------------------------------------- 指令 */

static void cmd_help(int argc, char **argv);

/* echo：印出參數。「> 檔名」與「>> 檔名」不歸它管：shell 在它開始之前就把 fd 1 換成檔案了（Step 27）*/
static void cmd_echo(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (i > 1) putc(' ');
        puts(argv[i]);
    }
    putc('\n');
}

/* rm：刪檔（Step 23）*/
static void cmd_rm(int argc, char **argv) {
    if (argc != 2) {
        eputs("usage: rm <file>\n");
        return;
    }
    int r = unlink(argv[1]);
    if (r < 0) {
        eputs("rm: ");
        eputs(argv[1]);
        eputs(r == -ENOENT ? ": no such file\n" : r == -EBUSY ? ": the file is open\n" :
              r == -EISDIR ? ": is a directory (try rmdir)\n" : ": cannot delete\n");
    }
}

/* mv：同一個目錄裡換名字（Step 57）。新的名字已經有檔案就換掉它 */
static void cmd_mv(int argc, char **argv) {
    if (argc != 3) {
        eputs("usage: mv <old name> <new name>\n");
        return;
    }
    int r = rename(argv[1], argv[2]);
    if (r < 0) {
        eputs("mv: ");
        eputs(argv[1]);
        eputs(r == -ENOENT ? ": no such file\n" : r == -EBUSY ? ": one of the files is open\n" : r == -EXDEV ? ": only inside one directory\n" :
              r == -EISDIR || r == -ENOTDIR ? ": one is a directory, the other a file\n" : ": cannot rename\n");
    }
}

/* Step 38：目錄的指令共用的錯誤訊息："cd: nosuch: no such file or directory" */
static void path_error(const char *cmd, const char *path, int r) {
    eputs(cmd);
    eputs(": ");
    eputs(path);
    if (r == -ENOENT)         eputs(": no such file or directory\n");
    else if (r == -ENOTDIR)   eputs(": not a directory\n");
    else if (r == -ENOTEMPTY) eputs(": not empty\n");
    else if (r == -EEXIST)    eputs(": already there\n");
    else if (r == -EBUSY)     eputs(": in use\n");
    else if (r == -ENOSPC)    eputs(": the disk or the root directory is full\n");
    else {
        eputs(": error (");
        eputd(r);
        eputs(")\n");
    }
}

/* cd：換目前的目錄，不給就回根目錄。只能是內建指令：子行程換的是它自己的，結束就沒了 */
static void cmd_cd(int argc, char **argv) {
    const char *to = argc > 1 ? argv[1] : "/";
    int r = argc > 2 ? -EINVAL : chdir(to);
    if (r < 0) path_error("cd", to, r);
}

static void cmd_pwd(int argc, char **argv) {
    (void)argc; (void)argv;
    char path[PATH_MAX + 1];
    int r = getcwd(path, sizeof path);
    if (r < 0) {
        path_error("pwd", ".", r);         /* 比 64 個字長（-34）：走得進來，但是叫不出名字 */
        return;
    }
    puts(path);
    putc('\n');
}

static void cmd_mkdir(int argc, char **argv) {
    int r = argc == 2 ? mkdir(argv[1]) : 0;
    if (argc != 2) eputs("usage: mkdir <directory>\n");
    if (r < 0) path_error("mkdir", argv[1], r);
}

static void cmd_rmdir(int argc, char **argv) {
    int r = argc == 2 ? rmdir(argv[1]) : 0;
    if (argc != 2) eputs("usage: rmdir <directory>\n");
    if (r < 0) path_error("rmdir", argv[1], r);
}

static void cmd_clear(int argc, char **argv) {
    (void)argc; (void)argv;
    putc('\f');
}

static void cmd_uptime(int argc, char **argv) {
    (void)argc; (void)argv;
    struct sysinfo si;
    sysinfo(&si);
    puts("uptime: ");
    putd((int)si.ticks);
    puts(" ticks (");
    putd((int)(si.ticks / si.hz));
    putc('.');
    unsigned frac = (si.ticks % si.hz) * 100 / si.hz;
    if (frac < 10) {
        putc('0');
    }
    putd((int)frac);
    puts(" s)\n");
}

static void cmd_mem(int argc, char **argv) {
    (void)argc; (void)argv;
    struct sysinfo si;
    sysinfo(&si);
    puts("mem: ");
    putd((int)si.free_frames);
    puts(" free frames (");
    putd((int)(si.free_frames / 256));
    puts(" MB), ");
    putd((int)si.promised);
    puts(" promised; heap ");
    putd((int)si.heap_pages);
    puts(" pages, ");
    putd((int)si.heap_blocks);
    puts(si.heap_blocks == 1 ? " block, " : " blocks, ");
    putd((int)si.heap_free);
    puts(si.heap_ok ? " bytes free\n" : " bytes free (heap corrupted!)\n");
    puts("swap: ");                    /* Step 36 */
    putd((int)si.swap_used);
    puts(" of ");
    putd((int)si.swap_pages);
    puts(" pages used, ");
    putd((int)si.swapped_out);
    puts(" out, ");
    putd((int)si.swapped_in);
    puts(" in, ");
    putd((int)si.text_dropped);
    puts(" text pages dropped\n");
}

/* sleep N：N 秒不讀鍵盤。Step 25 起是真的睡著（sleep 的 system call），不佔 CPU；
 * 這段時間 IRQ1 照樣把 scancode 放進 64 格的緩衝區，打太多就丟；醒來之後印出丟了幾個 */
static void cmd_sleep(int argc, char **argv) {
    unsigned sec = 0;
    const char *p = argc == 2 ? argv[1] : "";
    while (*p >= '0' && *p <= '9' && sec <= 60) {
        sec = sec * 10 + (unsigned)(*p++ - '0');
    }
    if (argc != 2 || *p || sec == 0 || sec > 60) {
        eputs("usage: sleep <seconds, 1-60>\n");
        return;
    }
    struct sysinfo before, now;
    sysinfo(&before);
    if (sleep((int)sec * 1000) < 0) {  /* Step 25：真的睡著；之前是一直 yield、一直看時間 */
        putc('\n');                    /* Step 28：Ctrl+C，不睡了 */
        return;
    }
    sysinfo(&now);
    unsigned lost = now.kbd_dropped - before.kbd_dropped;
    puts("sleep: ");
    putd((int)sec);
    puts(" s without reading the keyboard; ");
    putd((int)lost);
    puts(lost == 1 ? " scancode dropped\n" : " scancodes dropped\n");
}

static void cmd_ps(int argc, char **argv) {
    (void)argc; (void)argv;
    static struct psent list[PS_MAX];
    int n = ps(list, PS_MAX);
    puts("  PID  STATE    CPU  NAME\n");
    for (int i = 0; i < n; i++) {
        pad(dec_len(list[i].pid), 5);
        putd((int)list[i].pid);
        puts("  ");
        puts(list[i].state);
        pad(strlen(list[i].state), 9);
        if (list[i].cpu < 0) puts("  -"); else { pad(dec_len((unsigned)list[i].cpu), 3); putd(list[i].cpu); }
        puts("  ");
        puts(list[i].name);
        if (list[i].tid != list[i].pid) { puts(", thread "); putd((int)list[i].tid); }   /* Step 49：第一條以外的 */
        putc('\n');
    }
}

/* netstat（Step 44）：kernel 手上的 TCP 連線。程式關掉之後還在等的也看得到 */
#define CONN_MAX 32
static void cmd_netstat(int argc, char **argv) {
    (void)argc; (void)argv;
    static struct connent list[CONN_MAX];
    int n = netstat(list, CONN_MAX);
    if (n == 0) {
        puts("no TCP connections\n");
        return;
    }
    puts("  LOCAL  PEER                   STATE\n");
    for (int i = 0; i < n; i++) {
        int len = dec_len(list[i].peer_port) + 4;
        for (int shift = 24; shift >= 0; shift -= 8) len += dec_len(list[i].peer >> shift & 255);
        pad(dec_len(list[i].local), 7);
        putd((int)list[i].local);
        puts("  ");
        putip(list[i].peer);
        putc(':');
        putd((int)list[i].peer_port);
        pad(len, 23);
        puts(list[i].state);
        putc('\n');
    }
}

/* file_name（Step 24）：指令的名字 → 磁碟上的路徑。最後一段沒有「.」就補上 .ELF；太長 -36。
 *  Step 38：名字裡沒有「/」就一律到根目錄找（前面補一個「/」），所以 cd 到哪裡都還有 cat。
 *  這是最簡單的 PATH：只有一個地方可以找。要跑目前這個目錄裡的，就打 ./名字 */
static int file_name(const char *cmd, char *name) {
    int k = 0, dot = 0, slash = 0;
    for (int i = 0; cmd[i]; i++) slash |= cmd[i] == '/';
    if (!slash) name[k++] = '/';
    for (; *cmd; cmd++) {
        if (k == PATH_MAX) {
            return -ENAMETOOLONG;
        }
        name[k++] = *cmd;
        dot = *cmd == '.' || (dot && *cmd != '/');   /* 每一段重新算："../hello" 還是要補 */
    }
    if (!dot) {
        if (k + 4 > PATH_MAX) {
            return -ENAMETOOLONG;
        }
        name[k++] = '.'; name[k++] = 'E'; name[k++] = 'L'; name[k++] = 'F';
    }
    name[k] = 0;
    return 0;
}

/* finish：等 start 啟動的程式結束、收結束碼。回 0 = 收到了 */
static int finish(const char *name, int pid, int *code) {
    int w;
    do {
        w = wait(pid, code);
    } while (w == -EINTR);             /* Step 28：shell 自己收到 signal；子行程還在，接著等 */
    if (w < 0) {
        puts("shell: cannot wait for ");
        puts(name);
        puts(" (");
        putd(w);
        puts(")\n");
    } else if (*code < 0 || *code >= 128) {     /* 當掉是 -1，被 signal 結束是 128 加號碼 */
        puts("\033[m");                    /* 不是自己結束的：可能停在反白的中間，替它恢復（Step 57）*/
    }
    return w;
}

/* err_num：錯誤訊息加上號碼，印到 fd 2 */
static void err_num(const char *a, const char *b, int n) {
    eputs(a);
    eputs(b);
    eputd(n);
    eputs(")\n");
}

static void cannot_run(const char *name, int err) {
    err_num(name, ": cannot run (", err);
}

/* Step 28：Ctrl+C 從現在起送給 pgid 那一組。跑完一定要換回 shell 自己，不然之後的 Ctrl+C 送給已經不在的人 */
static void foreground(int pgid) {
    if (me) tcsetpgrp(pgid);
}

/* 被 Ctrl+C 結束的：游標停在那一行中間，換行再印提示字元 */
static void after_interrupt(int code) {
    if (code == 128 + SIGINT) putc('\n');
}

/* run NAME [ARGS]：啟動、等它結束、印出結束碼。直接打 NAME 也會執行（run_line），只是不印結束碼 */
static void cmd_run(int argc, char **argv) {
    if (argc < 2) {
        eputs("usage: run <file> [arguments]   (run hello = run HELLO.ELF)\n");
        return;
    }
    int code = 0;
    char name[PATH_MAX + 1];
    int pid = file_name(argv[1], name);
    if (pid == 0) {
        pid = spawnv(name, argv + 1);
    }
    if (me && pid > 0) {
        setpgid(pid, pid);
        foreground(pid);
        if (interrupted) kill(pid, SIGINT);   /* 換前景之前就按了：剛才送到 shell 這裡，轉給它 */
    }
    if (pid == -ENOENT || pid == -ENAMETOOLONG) {
        eputs(argv[1]);
        eputs(": no such file\n");
    } else if (pid < 0) {
        cannot_run(argv[1], pid);
    } else if (finish(argv[1], pid, &code) == 0) {
        foreground(me);
        after_interrupt(code);
        puts(argv[1]);
        puts(" exited with code ");
        putd(code);
        putc('\n');
    }
}

/* ls：名稱靠左、大小靠右，合起來 18 欄（和 Step 16 一樣）。Step 38：可以給路徑；目錄的大小寫 dir */
static void cmd_ls(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1] : ".";
    struct dirent d;
    unsigned n = 0, dirs = 0, total = 0;
    int r = argc > 2 ? -EINVAL : 0;
    for (int i = 0; r == 0 && (r = readdir(path, i, &d)) == 1; i++) {
        r = 0;
        if (d.name[0] == '.') continue;    /* . 與 ..：每個目錄都有，不用列 */
        puts("  ");
        if (d.dir) {
            puts(d.name);
            putc('/');
            pad(strlen(d.name) + 1 + 3, 18);
            puts("dir\n");
            dirs++;
            continue;
        }
        n++;
        puts(d.name);
        pad(strlen(d.name) + dec_len(d.size), 18);
        putd((int)d.size);
        putc('\n');
        total += d.size;
    }
    if (r < 0) {
        path_error("ls", path, r);
        return;
    }
    putd((int)n);
    puts(n == 1 ? " file, " : " files, ");
    putd((int)total);
    puts(" bytes");
    if (dirs) {
        puts(", ");
        putd((int)dirs);
        puts(dirs == 1 ? " directory" : " directories");
    }
    putc('\n');
}

/* kill PID（Step 28）：請它結束。程式可以接或忽略 SIGTERM，那是它的事 */
static void cmd_kill(int argc, char **argv) {
    int pid = 0;
    const char *p = argc == 2 ? argv[1] : "";
    while (*p >= '0' && *p <= '9' && pid < 1000000) {
        pid = pid * 10 + (*p++ - '0');
    }
    if (argc != 2 || *p || p == argv[1]) {
        eputs("usage: kill <pid>   (ps lists them)\n");
        return;
    }
    int r = kill(pid, SIGTERM);
    if (r < 0) {
        eputs("kill: ");
        eputs(argv[1]);
        eputs(r == -ESRCH ? ": no such process\n" : ": not a user process\n");
    }
}

static void cmd_reboot(int argc, char **argv) {
    (void)argc; (void)argv;
    reboot();
}

static int want_exit;

static void cmd_exit(int argc, char **argv) {
    (void)argc; (void)argv;
    want_exit = 1;
}

struct command {
    const char *name;
    const char *help;
    void (*run)(int argc, char **argv);
};

static const struct command commands[] = {
    { "help",   "list the commands",               cmd_help },
    { "echo",   "print the arguments",             cmd_echo },
    { "clear",  "clear the screen",                cmd_clear },
    { "uptime", "time since boot (PIT ticks)",     cmd_uptime },
    { "mem",    "free frames and heap usage",      cmd_mem },
    { "sleep",  "wait N seconds, not reading keys", cmd_sleep },
    { "ps",     "list the tasks",                  cmd_ps },
    { "netstat", "list the TCP connections",       cmd_netstat },
    { "kill",   "end a process (kill 12)",         cmd_kill },
    { "run",    "run a user program (run hello)",  cmd_run },
    { "ls",     "list a directory (ls docs)",      cmd_ls },
    { "cd",     "go to a directory (cd ..)",       cmd_cd },
    { "pwd",    "where am I",                      cmd_pwd },
    { "mkdir",  "make a directory",                cmd_mkdir },
    { "rmdir",  "delete an empty directory",       cmd_rmdir },
    { "reboot", "reset the machine",               cmd_reboot },
    { "rm",     "delete a file (rm hello.txt)",    cmd_rm },
    { "mv",     "rename a file (mv a.txt b.txt)",  cmd_mv },
    { "exit",   "leave the shell (init starts a new one)", cmd_exit },
};
#define NCOMMANDS ((int)(sizeof(commands) / sizeof(commands[0])))

static void cmd_help(int argc, char **argv) {
    (void)argc; (void)argv;
    for (int i = 0; i < NCOMMANDS; i++) {
        puts("  ");
        puts(commands[i].name);
        pad(strlen(commands[i].name), 8);
        puts("- ");
        puts(commands[i].help);
        putc('\n');
    }
    puts("  any other name runs NAME.ELF from the disk: cat notes.txt | wc\n");
}

/* ---------------------------------------------------------------- 解析與分派（Step 12 原樣）*/

static int parse(char *s, char **argv) {
    int argc = 0;
    for (;;) {
        while (*s == ' ') {
            *s++ = '\0';
        }
        if (*s == '\0') {
            return argc;
        }
        if (argc == ARGS_MAX) {
            return -1;
        }
        argv[argc++] = s;
        while (*s && *s != ' ') {
            s++;
        }
    }
}

/* ---------------------------------------------------------------- 管線與重導向（Step 27）*/
#define STAGES_MAX 4

struct stage {
    int argc;
    char *argv[ARGS_MAX + 1];              /* 多一格放結尾的 0：exec 靠它知道 argv 到哪裡為止 */
    char *out;                             /* 「> 檔名」；0 = 沒有 */
    int append;                            /* 是「>>」：接在後面（Step 37）*/
};
static struct stage stages[STAGES_MAX];

/* split：一行切成好幾段。先照「|」切，每一段再找「>」或「>>」，剩下的照空白切。
 *  記號直接改成 0，所以 a|b 前後沒有空白也切得開。回傳幾段；-1 = 寫錯了（已經印出原因）*/
static int split(char *s) {
    int n = 0;
    for (char *next = s; next; n++) {
        if (n == STAGES_MAX) {
            puts("too many commands in one line (at most 4)\n");
            return -1;
        }
        struct stage *g = &stages[n];
        char *part = next, *out = 0;
        int bad = 0;
        next = 0;
        for (char *p = part; *p; p++) {
            if (*p == '|') {
                *p = 0;
                next = p + 1;
                break;
            }
            if (*p == '>') {
                *p = 0;
                bad |= out != 0;           /* 一段只能有一個 > 或 >> */
                g->append = p[1] == '>';   /* Step 37：連在一起的兩個。中間有空白的 > > 是寫錯了 */
                if (g->append) *++p = 0;
                out = p + 1;
            }
        }
        g->argc = parse(part, g->argv);
        if (g->argc < 0) {
            puts("too many arguments (at most 8)\n");
            return -1;
        }
        g->argv[g->argc] = 0;
        g->out = 0;
        if (out) {
            char *words[ARGS_MAX];
            if (parse(out, words) != 1 || bad) {
                puts("syntax: command > file, command >> file\n");
                return -1;
            }
            g->out = words[0];
        }
        if (g->argc == 0 && (n || next || out)) {
            puts("syntax: command | command, command > file, command >> file\n");
            return -1;
        }
    }
    return n;
}

static const struct command *builtin(const char *name) {
    for (int i = 0; i < NCOMMANDS; i++) {
        if (str_eq(name, commands[i].name)) return &commands[i];
    }
    return 0;
}

/* 子行程：fd 0、1 換好之後變成那個程式。不會返回 */
static void run_stage(struct stage *g) {
    if (g->out) {
        int fd = g->append ? append(g->out) : creat(g->out);
        if (fd < 0) {
            eputs("shell: cannot create ");
            err_num(g->out, " (", fd);
            exit(1);
        }
        dup2(fd, 1);
        close(fd);                         /* fd 1 已經指到檔案了，這一個多餘 */
    }
    const struct command *c = builtin(g->argv[0]);
    if (c) {
        c->run(g->argc, g->argv);          /* 內建指令也在子行程裡跑：shell 自己的 fd 1 不用換來換去 */
        if (out_error) {
            err_num(g->argv[0], ": write failed (", out_error);   /* 磁碟滿了、下一段先結束了：不要默默留下半個檔案 */
        }
        exit(out_error != 0);
    }
    char name[PATH_MAX + 1];
    int e = file_name(g->argv[0], name);
    if (e == 0) {
        e = execv(name, g->argv);          /* 成功就不回來 */
    }
    if (e == -ENOENT || e == -ENAMETOOLONG) {
        eputs(g->argv[0]);
        eputs(": unknown command (try help)\n");
    } else {
        cannot_run(g->argv[0], e);
    }
    exit(127);
}

/* 每一段一個子行程，全部啟動之後才等。前一段的讀端留給下一段；shell 自己手上的每一端都要關，不然讀的人等不到檔尾 */
static void run_pipeline(int n) {
    int pids[STAGES_MAX], started = 0, in = -1, stopped = 0;
    for (int i = 0; i < n; i++) {
        int p[2] = { -1, -1 };
        int pid = i < n - 1 ? pipe(p) : 0;
        if (pid == 0) {
            pid = fork();
        }
        int group = started ? pids[0] : pid;   /* 第一段的 pid 當整條的 pgid（Step 28）*/
        if (pid == 0) {
            signal(SIGINT, SIG_DFL);       /* shell 的處理函式也被複製過來了：改回預設，Ctrl+C 才停得掉 */
            if (interrupted) exit(128 + SIGINT);   /* 改回去之前就收到了：不能當作沒看到 */
            if (me) setpgid(0, group);     /* 父子兩邊都設：不知道誰先跑，Ctrl+C 可能在任何時候來 */
            me = 0;
            if (in >= 0) {
                dup2(in, 0);
                close(in);
            }
            if (p[1] >= 0) {
                dup2(p[1], 1);
                close(p[0]);
                close(p[1]);
            }
            run_stage(&stages[i]);
        }
        if (in >= 0) close(in);
        if (p[1] >= 0) close(p[1]);
        in = p[0];
        if (pid < 0) {                     /* 記憶體或行程表不夠：已經啟動的會讀到檔尾、自己結束 */
            err_num("shell", ": cannot start a command (", pid);
            break;
        }
        if (me) setpgid(pid, group);
        if (!started) foreground(group);
        pids[started++] = pid;
    }
    if (in >= 0) close(in);
    for (int i = 0; me && interrupted && i < started; i++) {
        kill(pids[i], SIGINT);             /* 換前景之前就按了：剛才送到 shell 這裡，轉給它們 */
    }
    for (int i = 0; i < started; i++) {
        int code = 0;
        finish(stages[i].argv[0], pids[i], &code);
        stopped |= code == 128 + SIGINT;
    }
    foreground(me);
    after_interrupt(stopped ? 128 + SIGINT : 0);
}

static void run_line(char *s) {
    int n = split(s);
    if (n < 1 || stages[0].argc == 0) {
        return;                            /* 寫錯了，或整行是空的 */
    }
    const struct command *c = builtin(stages[0].argv[0]);
    if (n == 1 && !stages[0].out && c) {
        c->run(stages[0].argc, stages[0].argv);    /* 單獨一個內建指令：在 shell 自己裡面跑（exit 一定要這樣）*/
    } else {
        run_pipeline(n);
    }
}

/* ---------------------------------------------------------------- 主迴圈 */

/* getc：一次拿一個字。read(0) 一次可能給好幾個字（打字快的時候），沒用完的留到下一次：
 * Enter 後面已經打的字是下一行的開頭，不能丟 */
#define END_OF_INPUT (-1000)              /* 不是任何 -errno：標準輸入接在 pipe 上，寫端都關了（Step 27）*/
static char keys[16];
static int nkeys, next_key;

static int getc(void) {
    if (interrupted) {                     /* Ctrl+C 在 shell 醒著的時候來：read 不會回 -EINTR，要自己看 */
        nkeys = next_key = 0;              /* 之前拿到還沒用的字也不要了 */
        return -EINTR;
    }
    if (next_key == nkeys) {
        int n = read(0, keys, sizeof keys);
        if (n <= 0) {
            return n < 0 ? n : END_OF_INPUT;
        }
        nkeys = n;
        next_key = 0;
    }
    return keys[next_key++];
}

/* Ctrl+C 的時候 shell 自己在前景（正在等人打字）：記下來就好。睡著的 read 會因此回 -EINTR */
static void on_interrupt(int sig) {
    interrupted = sig;
}

int main(void) {
    signal(SIGINT, on_interrupt);
    me = getpid();
    if (tcsetpgrp(me) < 0) {               /* 沒有這一組：自己不是帶頭的 */
        me = 0;
    }
    puts("shell: type help for a list of commands.\n");
    while (!want_exit) {
        int len = 0, esc = 0;
        interrupted = 0;
        puts(PROMPT);
        for (;;) {
            int c = getc();
            if (c == END_OF_INPUT) {
                return 0;
            }
            if (c == -EINTR) {                   /* Step 28：Ctrl+C，打到一半的這一行不要了 */
                putc('\n');
                len = 0;
                break;
            }
            if (c < 0) {
                puts("shell: cannot read the keyboard (");
                putd(c);
                puts(")\n");
                return 1;
            }
            if (esc == 2) {                      /* 方向鍵這些是 ESC [ 開頭的一串，到字母或 ~ 為止：這裡用不到，整串不要（Step 57）*/
                if (c >= '@') esc = 0;
                if (c != '\n') continue;
            }
            if (c == 27 || (esc && c == '[')) {
                struct pollent p = { 0, POLL_IN, 0 };
                esc = c == '[' ? 2 : next_key < nkeys || poll(&p, 1, 0) > 0;       /* 後面馬上沒有東西：只是按了 Esc */
                continue;
            }
            esc = 0;
            if (c == '\n') {
                putc('\n');
                break;
            }
            if (c == '\b') {
                if (len > 0) {                   /* 緩衝區是空的就不退：不能把提示字元也擦掉 */
                    len--;
                    puts("\b \b");
                }
                continue;
            }
            if (c < ' ' || c > '~') {
                continue;                        /* Tab、Esc 等控制字元：不收 */
            }
            if (len < LINE_MAX) {                /* 滿了：不收也不印，畫面與緩衝區保持一致 */
                line[len++] = (char)c;
                putc((char)c);
            }
        }
        line[len] = '\0';
        run_line(line);
    }
    return 0;
}
