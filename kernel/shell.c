/* =============================================================================
 * shell.c — 互動式 shell（Step 12）
 * =============================================================================
 *
 * 【事件模型】IRQ1 只把 scancode 丟進環狀緩衝區（Step 8），這裡的主迴圈把它們一個一個翻成字元：
 *      wait_char → 行編輯 → Enter → parse（切成 argv）→ 查 commands[] → 執行 → 提示字元
 *  指令在主迴圈裡跑，不在中斷裡：指令跑得再久，鍵盤中斷照樣進來、照樣把按鍵存好。
 *
 * 【行編輯】緩衝區 line[] 與畫面要一直一致：
 *      可見字元：放進緩衝區、印出來（緩衝區滿了就兩邊都不動）
 *      Backspace：緩衝區少一個字元；畫面印 "\b \b"（左移、用空白蓋掉、再左移）
 *      Enter：換行，交給 run_line
 *  行長上限 64：提示字元 8 個字元 + 64 < 80 欄，整行在同一列，Backspace 不用跨列。
 *
 * 【指令表】一個陣列：名字、說明、函式。加指令 = 加一列，help 自動列出來。
 * ========================================================================== */

#include "shell.h"
#include "vga.h"
#include "keyboard.h"
#include "pit.h"
#include "pmm.h"
#include "heap.h"
#include "print.h"
#include "io.h"
#include "task.h"
#include "process.h"
#include "fat.h"

/* wait_char：等到鍵盤給出一個字元（Step 8；hlt 與空窗的說明見 Step 8 的章）*/
static char wait_char(void) {
    int c;
    while ((c = keyboard_getchar()) < 0) {
        process_reap_orphans();        /* Step 20：等按鍵的空檔，pid 0 順便收孤兒 */
        __asm__ volatile ("hlt");
    }
    return (char)c;
}

static int str_eq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

/* ---------------------------------------------------------------- 指令 */

static void cmd_help(int argc, char **argv);

static void cmd_echo(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (i > 1) {
            vga_putchar(' ');
        }
        vga_write(argv[i]);
    }
    vga_putchar('\n');
}

static void cmd_clear(int argc, char **argv) {
    (void)argc;
    (void)argv;
    vga_clear();
}

static void cmd_uptime(int argc, char **argv) {
    (void)argc;
    (void)argv;
    uint32_t t = pit_ticks();
    vga_write("uptime: ");
    print_dec(t);
    vga_write(" ticks (");
    print_dec(t / PIT_HZ);
    vga_putchar('.');
    uint32_t frac = (t % PIT_HZ) * 100 / PIT_HZ;   /* 小數點後兩位 */
    if (frac < 10) {
        vga_putchar('0');
    }
    print_dec(frac);
    vga_write(" s)\n");
}

/* sleep N：N 秒不讀鍵盤（ROADMAP 待辦三的驗收工具）。這段時間 IRQ1 照樣把 scancode 放進
 * 64 格的環狀緩衝區，打太多就會滿、開始丟；醒來之後印出丟了幾個，剩下的按鍵交給下一行。 */
static void cmd_sleep(int argc, char **argv) {
    uint32_t sec = 0;
    const char *p = argc == 2 ? argv[1] : "";
    while (*p >= '0' && *p <= '9' && sec <= 60) {
        sec = sec * 10 + (uint32_t)(*p++ - '0');
    }
    if (argc != 2 || *p || sec == 0 || sec > 60) {
        vga_write("usage: sleep <seconds, 1-60>\n");
        return;
    }
    struct kbd_stats before, after;
    keyboard_stats(&before);
    uint32_t start = pit_ticks();
    while (pit_ticks() - start < sec * PIT_HZ) {
        __asm__ volatile ("hlt");            /* 只等計時器，不呼叫 keyboard_getchar */
    }
    keyboard_stats(&after);
    vga_write("sleep: ");
    print_dec(sec);
    vga_write(" s without reading the keyboard; ");
    uint32_t lost = after.dropped - before.dropped;
    print_dec(lost);
    vga_write(lost == 1 ? " scancode dropped\n" : " scancodes dropped\n");
}

/* pad：先印空白，讓接著印的東西佔滿 width 欄（靠右對齊用；width 以內才補）*/
static void pad(uint32_t len, uint32_t width) {
    for (; len < width; len++) {
        vga_putchar(' ');
    }
}

static uint32_t dec_len(uint32_t v) {
    uint32_t n = 1;
    while (v >= 10) {
        v /= 10;
        n++;
    }
    return n;
}

/* ps：列出每個 task（Step 13）。先關中斷抄一份快照再印，不邊走環邊印（見 task_snapshot）*/
#define PS_MAX 16
static void cmd_ps(int argc, char **argv) {
    (void)argc;
    (void)argv;
    struct task_info info[PS_MAX];
    uint32_t n = task_snapshot(info, PS_MAX);
    vga_write("  PID  STATE    NAME\n");
    for (uint32_t i = 0; i < n; i++) {
        pad(dec_len(info[i].pid), 5);        /* pid 靠右對齊在 5 欄 */
        print_dec(info[i].pid);
        vga_write("  ");
        const char *st = task_state_name(info[i].state);
        uint32_t len = 0;
        while (st[len]) len++;
        vga_write(st);
        pad(len, 9);                         /* 狀態欄寬 9 */
        vga_write(info[i].name);
        vga_putchar('\n');
    }
}

/* run NAME：執行內建的使用者程式、等它結束、印出結束碼（Step 15）*/
static void cmd_run(int argc, char **argv) {
    if (argc != 2) {
        vga_write("usage: run <file>   (run hello = run HELLO.ELF)\n");
        return;
    }
    /* Step 17：程式是檔案系統裡的 ELF。名字沒有「.」就補上 .ELF */
    char name[16];
    int k = 0, dot = 0;
    for (; argv[1][k] && k < 11; k++) {
        name[k] = argv[1][k];
        dot |= argv[1][k] == '.';
    }
    if (argv[1][k]) {
        vga_write(argv[1]);
        vga_write(": name too long\n");
        return;
    }
    if (!dot) {
        name[k++] = '.'; name[k++] = 'E'; name[k++] = 'L'; name[k++] = 'F';
    }
    name[k] = 0;
    uint32_t pid;
    int32_t code;
    int r = process_run(name, &pid, &code);
    if (r == PROC_NOT_FOUND) {
        vga_write(argv[1]);
        vga_write(": no such file\n");
        return;
    }
    if (r != 0) {
        vga_write("run: cannot start ");
        vga_write(argv[1]);
        vga_putchar('\n');
        return;
    }
    vga_write(argv[1]);
    vga_write(" exited with code ");
    if (code < 0) {
        vga_putchar('-');
        code = -code;
    }
    print_dec((uint32_t)code);
    vga_putchar('\n');
}

/* ls：根目錄的檔案與大小（Step 16）。名稱靠左 12 格、大小靠右 6 格 */
static void cmd_ls(int argc, char **argv) {
    (void)argc; (void)argv;
    struct fat_file f;
    uint32_t n = 0, total = 0;
    for (; fat_dir(n, &f); n++) {
        vga_write("  ");
        vga_write(f.name);
        uint32_t w = 0, v = f.size;
        do { w++; v /= 10; } while (v);
        for (uint32_t i = 0; f.name[i]; i++) w++;
        for (; w < 18; w++) vga_putchar(' ');
        print_dec(f.size);
        vga_putchar('\n');
        total += f.size;
    }
    print_dec(n);
    vga_write(n == 1 ? " file, " : " files, ");
    print_dec(total);
    vga_write(" bytes\n");
}

/* cat：一次讀一個磁區那麼多，照原樣印出來（Step 16） */
static void cmd_cat(int argc, char **argv) {
    if (argc != 2) {
        vga_write("usage: cat <file>\n");
        return;
    }
    struct fat_file f;
    if (fat_open(argv[1], &f) != 0) {
        vga_write("cat: ");
        vga_write(argv[1]);
        vga_write(": no such file\n");
        return;
    }
    char buf[512];
    uint32_t off = 0;
    for (;;) {
        int n = fat_read(&f, off, buf, sizeof buf);
        if (n < 0) {
            vga_write("cat: ");
            vga_write(argv[1]);
            vga_write(": broken FAT chain\n");
            return;
        }
        if (n == 0) {
            return;
        }
        for (int i = 0; i < n; i++) {
            vga_putchar(buf[i]);
        }
        off += (uint32_t)n;
    }
}

static void cmd_mem(int argc, char **argv) {
    (void)argc;
    (void)argv;
    uint32_t frames = pmm_free_count();
    uint32_t blocks, free_blocks, free_bytes, pages;
    int walk = heap_walk(&blocks, &free_blocks, &free_bytes, &pages);
    vga_write("mem: ");
    print_dec(frames);
    vga_write(" free frames (");
    print_dec(frames / 256);                       /* 256 頁 = 1 MB */
    vga_write(" MB); heap ");
    print_dec(pages);
    vga_write(" pages, ");
    print_dec(blocks);
    vga_write(blocks == 1 ? " block, " : " blocks, ");
    print_dec(free_bytes);
    vga_write(walk == 0 ? " bytes free\n" : " bytes free (heap corrupted!)\n");
}

static void cmd_reboot(int argc, char **argv) {
    (void)argc;
    (void)argv;
    vga_write("rebooting...\n");
    /* 8042 鍵盤控制器的 0xFE 命令：拉一下 CPU 的 RESET 線。先等它的輸入緩衝區空了（狀態 bit 1 = 0）*/
    __asm__ volatile ("cli");
    for (uint32_t tries = 0; (inb(0x64) & 0x02) && tries < 100000; tries++) {
        /* 有上限：沒有 8042 的機器上 0x64 讀到 0xFF，bit 1 永遠是 1，不能等到天荒地老 */
    }
    outb(0x64, 0xFE);
    vga_write("reboot: the keyboard controller did not reset the CPU\n");
    for (;;) {
        __asm__ volatile ("hlt");
    }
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
    { "cat",    "print a file (cat notes.txt)",    cmd_cat },
    { "reboot", "reset the machine",               cmd_reboot },
};
#define NCOMMANDS (sizeof(commands) / sizeof(commands[0]))

static void cmd_help(int argc, char **argv) {
    (void)argc;
    (void)argv;
    for (uint32_t i = 0; i < NCOMMANDS; i++) {
        vga_write("  ");
        vga_write(commands[i].name);
        uint32_t len = 0;                          /* 名字補空白到 8 個字元，說明才對得齊 */
        while (commands[i].name[len]) {
            len++;
        }
        for (; len < 8; len++) {
            vga_putchar(' ');
        }
        vga_write("- ");
        vga_write(commands[i].help);
        vga_putchar('\n');
    }
}

/* ---------------------------------------------------------------- 解析與分派 */

/* parse：把一行就地切成參數。空白換成 '\0'，argv[i] 指向每個參數的開頭；連續的空白只算一個分隔。
 * 回傳參數個數；超過 SHELL_ARGS_MAX 個回 -1（不默默丟掉後面的參數）*/
static int parse(char *line, char **argv) {
    int argc = 0;
    char *p = line;
    for (;;) {
        while (*p == ' ') {
            *p++ = '\0';
        }
        if (*p == '\0') {
            break;
        }
        if (argc == SHELL_ARGS_MAX) {
            return -1;                             /* 還有參數，argv 卻滿了 */
        }
        argv[argc++] = p;
        while (*p && *p != ' ') {
            p++;
        }
    }
    return argc;
}

static void run_line(char *line) {
    char *argv[SHELL_ARGS_MAX];
    int argc = parse(line, argv);
    if (argc == 0) {
        return;                                    /* 空行：什麼都不做，直接給下一個提示字元 */
    }
    if (argc < 0) {
        vga_write("too many arguments (at most 8)\n");
        return;
    }
    for (uint32_t i = 0; i < NCOMMANDS; i++) {
        if (str_eq(argv[0], commands[i].name)) {
            commands[i].run(argc, argv);
            return;
        }
    }
    vga_write(argv[0]);
    vga_write(": unknown command (try help)\n");
}

/* ---------------------------------------------------------------- 主迴圈 */

void shell_run(void) {
    char *line = kmalloc(SHELL_LINE_MAX + 1);      /* 行緩衝區從 Step 11 的 heap 拿 */
    if (!line) {
        vga_write("shell: no memory for the line buffer\n");
        for (;;) {
            __asm__ volatile ("hlt");
        }
    }
    vga_write("shell: type help for a list of commands.\n");
    for (;;) {
        uint32_t len = 0;
        vga_write(SHELL_PROMPT);
        for (;;) {
            char c = wait_char();
            if (c == '\n') {
                vga_putchar('\n');
                break;
            }
            if (c == '\b') {
                if (len > 0) {                     /* 緩衝區是空的就不退：不能把提示字元也擦掉 */
                    len--;
                    vga_write("\b \b");
                }
                continue;
            }
            if (c < ' ' || c > '~') {
                continue;                          /* Tab、Esc 等控制字元：不收 */
            }
            if (len < SHELL_LINE_MAX) {            /* 滿了：不收也不印，畫面與緩衝區保持一致 */
                line[len++] = c;
                vga_putchar(c);
            }
        }
        line[len] = '\0';
        run_line(line);
    }
}
