/* =============================================================================
 * shell.c — ring 3 的 shell（Step 21；Step 12 的 kernel/shell.c 搬過來）
 * =============================================================================
 *  和 Step 12 的 shell 做一樣的事：印提示字元、行編輯、切參數、查指令表執行。差別只在它碰不到 kernel：
 *    鍵盤        read(0, …)       有幾個字就拿幾個（Step 20），回顯與 Backspace 由 shell 自己做
 *    畫面        write(1, …)      clear 寫一個 '\f'（換頁），kernel 的 vga_putchar 把它當成清畫面
 *    ls          readdir          根目錄的第 i 個檔案
 *    rm          unlink           Step 23
 *    run         spawnv + wait    Step 20（Step 24 起可以帶參數）
 *    其他名字    fork + exec      不在指令表裡就補上 .ELF、從磁碟執行（Step 24；Step 27 起用 fork、exec）
 *    a | b、> 檔名  fork、pipe、dup2、exec   Step 27：每一段一個子行程，在 exec 之前換好 fd 0、1
 *    uptime、mem、sleep  sysinfo  tick、空頁框、heap、丟掉的 scancode
 *    ps          ps               task 的快照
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

static int str_eq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void putc(char c) {
    write(1, &c, 1);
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

/* echo：印出參數。「> 檔名」不歸它管：shell 在它開始之前就把 fd 1 換成檔案了（Step 27）*/
static void cmd_echo(int argc, char **argv) {
    int bad = 0;                           /* 寫檔案可能失敗（磁碟滿了）：記下第一個錯誤 */
    for (int i = 1; i <= argc; i++) {      /* 參數之間一個空白，最後換行 */
        int w = i < argc ? write(1, argv[i], strlen(argv[i])) : 0;
        if (w >= 0 && (i < argc - 1 || i == argc)) {
            w = write(1, i == argc ? "\n" : " ", 1);
        }
        if (w < 0 && !bad) bad = w;
    }
    if (bad) {
        eputs("echo: write failed\n");
    }
}

/* rm：刪檔（Step 23）*/
static void cmd_rm(int argc, char **argv) {
    if (argc != 2) {
        puts("usage: rm <file>\n");
        return;
    }
    int r = unlink(argv[1]);
    if (r < 0) {
        puts("rm: ");
        puts(argv[1]);
        puts(r == -ENOENT ? ": no such file\n" : r == -EBUSY ? ": the file is open\n" : ": cannot delete\n");
    }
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
    puts(" MB); heap ");
    putd((int)si.heap_pages);
    puts(" pages, ");
    putd((int)si.heap_blocks);
    puts(si.heap_blocks == 1 ? " block, " : " blocks, ");
    putd((int)si.heap_free);
    puts(si.heap_ok ? " bytes free\n" : " bytes free (heap corrupted!)\n");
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
        puts("usage: sleep <seconds, 1-60>\n");
        return;
    }
    struct sysinfo before, now;
    sysinfo(&before);
    sleep((int)sec * 1000);            /* Step 25：真的睡著；之前是一直 yield、一直看時間 */
    sysinfo(&now);
    unsigned lost = now.kbd_dropped - before.kbd_dropped;
    puts("sleep: ");
    putd((int)sec);
    puts(" s without reading the keyboard; ");
    putd((int)lost);
    puts(lost == 1 ? " scancode dropped\n" : " scancodes dropped\n");
}

#define PS_MAX 16
static void cmd_ps(int argc, char **argv) {
    (void)argc; (void)argv;
    static struct psent list[PS_MAX];
    int n = ps(list, PS_MAX);
    puts("  PID  STATE    NAME\n");
    for (int i = 0; i < n; i++) {
        pad(dec_len(list[i].pid), 5);
        putd((int)list[i].pid);
        puts("  ");
        puts(list[i].state);
        pad(strlen(list[i].state), 9);
        puts(list[i].name);
        putc('\n');
    }
}

/* file_name（Step 24）：指令的名字 → 磁碟上的檔名。沒有「.」就補上 .ELF；太長 -36 */
static int file_name(const char *cmd, char *name) {
    int k = 0, dot = 0;
    for (; cmd[k]; k++) {
        if (k == NAME_MAX) {
            return -ENAMETOOLONG;
        }
        name[k] = cmd[k];
        dot |= cmd[k] == '.';
    }
    if (!dot) {
        if (k + 4 > NAME_MAX) {
            return -ENAMETOOLONG;          /* 補上 .ELF 之後太長：磁碟上不會有這個檔 */
        }
        name[k++] = '.'; name[k++] = 'E'; name[k++] = 'L'; name[k++] = 'F';
    }
    name[k] = 0;
    return 0;
}

/* finish：等 start 啟動的程式結束、收結束碼。回 0 = 收到了 */
static int finish(const char *name, int pid, int *code) {
    int w = wait(pid, code);
    if (w < 0) {
        puts("shell: cannot wait for ");
        puts(name);
        puts(" (");
        putd(w);
        puts(")\n");
    }
    return w;
}

/* err_num：錯誤訊息加上號碼，印到 fd 2 */
static void err_num(const char *a, const char *b, int n) {
    dup2(2, 1);                            /* 只在馬上要結束的子行程、或 fd 1 本來就是主控台的時候呼叫 */
    puts(a);
    puts(b);
    putd(n);
    puts(")\n");
}

static void cannot_run(const char *name, int err) {
    err_num(name, ": cannot run (", err);
}

/* run NAME [ARGS]：啟動、等它結束、印出結束碼。直接打 NAME 也會執行（run_line），只是不印結束碼 */
static void cmd_run(int argc, char **argv) {
    if (argc < 2) {
        puts("usage: run <file> [arguments]   (run hello = run HELLO.ELF)\n");
        return;
    }
    int code = 0;
    char name[NAME_MAX + 1];
    int pid = file_name(argv[1], name);
    if (pid == 0) {
        pid = spawnv(name, argv + 1);
    }
    if (pid == -ENOENT || pid == -ENAMETOOLONG) {
        puts(argv[1]);
        puts(": no such file\n");
    } else if (pid < 0) {
        cannot_run(argv[1], pid);
    } else if (finish(argv[1], pid, &code) == 0) {
        puts(argv[1]);
        puts(" exited with code ");
        putd(code);
        putc('\n');
    }
}

/* ls：名稱靠左、大小靠右，合起來 18 欄（和 Step 16 一樣）*/
static void cmd_ls(int argc, char **argv) {
    (void)argc; (void)argv;
    struct dirent d;
    unsigned n = 0, total = 0;
    for (; readdir((int)n, &d) == 1; n++) {
        puts("  ");
        puts(d.name);
        pad(strlen(d.name) + dec_len(d.size), 18);
        putd((int)d.size);
        putc('\n');
        total += d.size;
    }
    putd((int)n);
    puts(n == 1 ? " file, " : " files, ");
    putd((int)total);
    puts(" bytes\n");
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
    { "run",    "run a user program (run hello)",  cmd_run },
    { "ls",     "list the files on the RAM disk",  cmd_ls },
    { "reboot", "reset the machine",               cmd_reboot },
    { "rm",     "delete a file (rm hello.txt)",    cmd_rm },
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
};
static struct stage stages[STAGES_MAX];

/* split：一行切成好幾段。先照「|」切，每一段再找「>」，剩下的照空白切。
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
                bad |= out != 0;           /* 一段只能有一個 > */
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
                puts("syntax: command > file\n");
                return -1;
            }
            g->out = words[0];
        }
        if (g->argc == 0 && (n || next || out)) {
            puts("syntax: command | command, command > file\n");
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
        int fd = creat(g->out);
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
        exit(0);
    }
    char name[NAME_MAX + 1];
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
    int pids[STAGES_MAX], started = 0, in = -1;
    for (int i = 0; i < n; i++) {
        int p[2] = { -1, -1 };
        int pid = i < n - 1 ? pipe(p) : 0;
        if (pid == 0) {
            pid = fork();
        }
        if (pid == 0) {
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
        pids[started++] = pid;
    }
    if (in >= 0) close(in);
    for (int i = 0; i < started; i++) {
        int code;
        wait(pids[i], &code);
    }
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
static char keys[16];
static int nkeys, next_key;

static int getc(void) {
    if (next_key == nkeys) {
        int n = read(0, keys, sizeof keys);
        if (n < 0) {
            return n;
        }
        nkeys = n;
        next_key = 0;
    }
    return keys[next_key++];
}

int main(void) {
    puts("shell: type help for a list of commands.\n");
    while (!want_exit) {
        int len = 0;
        puts(PROMPT);
        for (;;) {
            int c = getc();
            if (c < 0) {
                puts("shell: cannot read the keyboard (");
                putd(c);
                puts(")\n");
                return 1;
            }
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
