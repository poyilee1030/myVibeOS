/* =============================================================================
 * term.c — TERM.ELF：視窗裡的終端機（Step 56）
 * =============================================================================
 *  以前 kernel 的主控台做的事，換成一個 ring 3 的程式做：按鍵變成字、字變成畫面、換行、退格、捲動。
 *  shell 在 pty 的另一頭，它不知道自己不在真的鍵盤與螢幕前面。
 *
 *  【先記在格子裡，最後才畫】shell 一次可能印幾千個字。收到的字先改 cells，只記下哪幾列變了；手上的都讀完才畫、
 *   才告訴桌面。每來一個字就畫一次的話，cat 一個大檔要好幾秒。
 *
 *  【關掉】shell 結束：read 讀到檔尾，這個程式也結束，桌面就拿掉視窗。
 *   視窗先關掉：這個程式被結束，pty 的這一頭沒有人了，shell 與它開的程式收到 SIGHUP（kernel/pty.c）。
 * ========================================================================== */
#include "ansi.h"
#include "keys.h"
#include "win.h"

#define COLS ANSI_COLS
#define ROWS ANSI_ROWS
#define REVERSE 0x100                             /* cells 的這個位元：那一格反白（Step 57）*/
#define PAPER 0x101418
#define INK   0xD0D8D0

static struct win w;
static unsigned short cells[ROWS][COLS];
static struct ansi ansi;
static int cx, cy;
static unsigned changed;                          /* 第 n 個位元：第 n 列要重畫 */

static int cell(char c) {
    return (unsigned char)c | (ansi.reverse ? REVERSE : 0);
}

static void clear_row(int y, int x) {
    for (; x < COLS; x++) cells[y][x] = (unsigned short)cell(' ');
    changed |= 1u << y;
}

static void newline(void) {
    cx = 0;
    if (cy < ROWS - 1) {
        cy++;
        return;
    }
    for (int y = 0; y < ROWS - 1; y++) {
        for (int x = 0; x < COLS; x++) cells[y][x] = cells[y + 1][x];
    }
    clear_row(ROWS - 1, 0);
    changed = ~0u;
}

/* 和 kernel/vga.c 的 vga_putchar 一樣的規矩：打到第 80 格就換行；ESC 開頭的一串是命令（kernel/ansi.h）*/
static void put(char c) {
    int what = ansi_feed(&ansi, c);
    changed |= 1u << cy;                          /* 游標原本在這一列 */
    if (what == ANSI_MOVE) {
        cy = ansi.row;
        cx = ansi.col;
        changed |= 1u << cy;
    }
    if (what == ANSI_CLEAR_LINE) clear_row(cy, cx);
    for (int y = 0; what == ANSI_CLEAR_ALL && y < ROWS; y++) clear_row(y, 0);
    if (what != ANSI_PRINT) return;
    switch (c) {
    case '\n': newline(); break;
    case '\r': cx = 0; break;
    case '\b': if (cx > 0) cx--; break;
    case '\t': cx = (cx + 8) & ~7; if (cx >= COLS) newline(); break;
    case '\f':
        for (int y = 0; y < ROWS; y++) clear_row(y, 0);
        cx = cy = 0;
        break;
    default:
        cells[cy][cx++] = (unsigned short)cell(c);
        if (cx == COLS) newline();
    }
    changed |= 1u << cy;
}

static void draw(void) {
    int top = 0, bottom = ROWS - 1;
    if (!(changed & ((1u << ROWS) - 1))) return;
    while (!(changed >> top & 1)) top++;
    while (!(changed >> bottom & 1)) bottom--;
    for (int y = top; y <= bottom; y++) {
        if (!(changed >> y & 1)) continue;
        for (int x = 0, n; x < COLS; x += n) {    /* 一次畫顏色一樣的一段 */
            char line[COLS + 1];
            int reverse = cells[y][x] & REVERSE;
            for (n = 0; x + n < COLS && (cells[y][x + n] & REVERSE) == reverse; n++) line[n] = cells[y][x + n] & 255 ? (char)cells[y][x + n] : ' ';
            line[n] = 0;
            fill(&w.in, x * GLYPH_W, y * GLYPH_H, n * GLYPH_W, GLYPH_H, reverse ? INK : PAPER);
            text(&w.in, w.font, x * GLYPH_W, y * GLYPH_H, line, reverse ? PAPER : INK);
        }
    }
    fill(&w.in, cx * GLYPH_W, cy * GLYPH_H + GLYPH_H - 2, GLYPH_W, 2, 0xFFFFFF);   /* 游標 */
    win_show(&w, 0, top * GLYPH_H, COLS * GLYPH_W, (bottom - top + 1) * GLYPH_H);
    changed = 0;
}

static int start_shell(int *fd) {
    int p[2], pid;
    if (pty(p) != 0) return -1;
    pid = fork();
    if (pid == 0) {
        for (int i = 0; i < 3; i++) dup2(p[1], i);
        for (int i = 3; i < 32; i++) close(i);    /* p[0] 一定要關：留著的話，終端機關了，shell 也收不到 SIGHUP。還有視窗的那三個 */
        setpgid(0, 0);                            /* 自己一組，當這個終端機的前景 */
        char *args[] = { "shell", 0 };
        execv("/SHELL.ELF", args);
        exit(1);
    }
    close(p[1]);                                  /* 這一頭也不能留：留著就等不到「shell 結束了」*/
    *fd = p[0];
    return pid;
}

int main(void) {
    struct keys keys = { 0, 0, 0 };
    static char buf[1024];
    int tty;
    if (win_open(&w, "Terminal") != 0) {
        puts("term: open it on the desk: desk term\n");
        return 1;
    }
    if (w.in.w < COLS * GLYPH_W || w.in.h < ROWS * GLYPH_H) return 1;      /* 桌面給的比 80×25 小：畫下去會寫到外面 */
    for (int y = 0; y < ROWS; y++) clear_row(y, 0);
    if (start_shell(&tty) < 0) {
        return 1;
    }
    for (;;) {
        draw();
        struct pollent p[2] = { { tty, POLL_IN, 0 }, { WIN_EVENTS, POLL_IN, 0 } };
        if (poll(p, 2, -1) < 0) continue;
        if (p[1].ready) {
            struct event e;
            win_event(&e, 0);
            char bytes[KEY_BYTES];
            int n = key_bytes(&keys, &e, bytes);
            if (n > 0) write(tty, bytes, n);      /* 一個鍵的幾個 byte 一起寫：分開寫的話，讀的人可能只拿到 ESC */
        }
        for (int rounds = 0; p[0].ready && rounds < 8; rounds++) {   /* 一直印不停的程式，也要讓按鍵有機會進來 */
            int n = read(tty, buf, sizeof buf);
            if (n <= 0) return 0;
            for (int i = 0; i < n; i++) put(buf[i]);
            poll(p, 1, 0);
        }
    }
}
