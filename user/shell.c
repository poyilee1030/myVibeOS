/* =============================================================================
 * shell.c — ring 3 的 shell（Step 21；Step 12 的 kernel/shell.c 搬過來）
 * =============================================================================
 *  和 Step 12 的 shell 做一樣的事：印提示字元、行編輯、切參數、查指令表執行。差別只在它碰不到 kernel：
 *    鍵盤        read(0, …)       有幾個字就拿幾個（Step 20），回顯與 Backspace 由 shell 自己做
 *    畫面        write(1, …)      clear 寫一個 '\f'（換頁），kernel 的 vga_putchar 把它當成清畫面
 *    ls          readdir          根目錄的第 i 個檔案
 *    echo > 檔名  creat/write/close Step 23
 *    rm          unlink           Step 23
 *    run         spawnv + wait    Step 20（Step 24 起可以帶參數）
 *    其他名字    spawnv + wait    Step 24：不在指令表裡就補上 .ELF、從磁碟執行（cat、wc 都是這樣來的）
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

/* echo：印出參數。Step 23：最後兩個參數是「> 檔名」就寫進那個檔案（沒有就建、有就清空）*/
static void cmd_echo(int argc, char **argv) {
    int fd = 1;
    if (argc >= 3 && str_eq(argv[argc - 2], ">")) {
        fd = creat(argv[argc - 1]);
        if (fd < 0) {
            puts("echo: cannot create ");
            puts(argv[argc - 1]);
            puts(" (");
            putd(fd);
            puts(")\n");
            return;
        }
        argc -= 2;
    }
    int bad = 0;                           /* 寫檔案可能失敗（磁碟滿了）：記下第一個錯誤 */
    for (int i = 1; i < argc; i++) {
        if (i > 1) {
            int w = write(fd, " ", 1);
            if (w < 0 && !bad) bad = w;
        }
        int w = write(fd, argv[i], strlen(argv[i]));
        if (w < 0 && !bad) bad = w;
    }
    int w = write(fd, "\n", 1);
    if (w < 0 && !bad) bad = w;
    if (fd != 1) {
        close(fd);
        if (bad) {
            puts("echo: write failed (");
            putd(bad);
            puts(")\n");
        }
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

/* sleep N：N 秒不讀鍵盤。kernel 沒有 sleep 的 system call：看 tick 數，沒到就 yield。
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
    do {
        yield();
        sysinfo(&now);
    } while (now.ticks - before.ticks < sec * before.hz);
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

/* start（Step 24）：從磁碟啟動 argv[0]，argv 原樣交給它。名字沒有「.」就補上 .ELF；回傳 pid 或負的錯誤碼。
 *  argv 指到 line[] 裡：shell 在等的期間不會動它，而且 kernel 在 spawn 返回之前就抄走了 */
static int start(char **argv) {
    char name[NAME_MAX + 1];
    int k = 0, dot = 0;
    for (; argv[0][k]; k++) {
        if (k == NAME_MAX) {
            return -ENAMETOOLONG;
        }
        name[k] = argv[0][k];
        dot |= argv[0][k] == '.';
    }
    if (!dot) {
        if (k + 4 > NAME_MAX) {
            return -ENAMETOOLONG;          /* 補上 .ELF 之後太長：磁碟上不會有這個檔 */
        }
        name[k++] = '.'; name[k++] = 'E'; name[k++] = 'L'; name[k++] = 'F';
    }
    name[k] = 0;
    return spawnv(name, argv);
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

static void cannot_run(const char *name, int err) {
    puts(name);
    puts(": cannot run (");
    putd(err);
    puts(")\n");
}

/* run NAME [ARGS]：啟動、等它結束、印出結束碼。直接打 NAME 也會執行（run_line），只是不印結束碼 */
static void cmd_run(int argc, char **argv) {
    if (argc < 2) {
        puts("usage: run <file> [arguments]   (run hello = run HELLO.ELF)\n");
        return;
    }
    int code = 0;
    int pid = start(argv + 1);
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
    puts("  any other name runs NAME.ELF from the disk: cat notes.txt, wc notes.txt\n");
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

static void run_line(char *s) {
    char *argv[ARGS_MAX + 1];              /* 多一格放結尾的 0：spawnv 靠它知道 argv 到哪裡為止 */
    int argc = parse(s, argv);
    if (argc == 0) {
        return;
    }
    if (argc < 0) {
        puts("too many arguments (at most 8)\n");
        return;
    }
    argv[argc] = 0;
    for (int i = 0; i < NCOMMANDS; i++) {
        if (str_eq(argv[0], commands[i].name)) {
            commands[i].run(argc, argv);
            return;
        }
    }
    /* Step 24：不是內建指令，就是磁碟上的程式 */
    int code;
    int pid = start(argv);
    if (pid == -ENOENT || pid == -ENAMETOOLONG) {
        puts(argv[0]);
        puts(": unknown command (try help)\n");
    } else if (pid < 0) {
        cannot_run(argv[0], pid);
    } else {
        finish(argv[0], pid, &code);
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
