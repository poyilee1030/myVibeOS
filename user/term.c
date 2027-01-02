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
#include "keys.h"
#include "win.h"

#define COLS 80
#define ROWS 25
#define PAPER 0x101418
#define INK   0xD0D8D0

static struct win w;
static char cells[ROWS][COLS];
static int cx, cy;
static unsigned changed;                          /* 第 n 個位元：第 n 列要重畫 */

static void clear_row(int y) {
    for (int x = 0; x < COLS; x++) cells[y][x] = ' ';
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
    clear_row(ROWS - 1);
    changed = ~0u;
}

/* 和 kernel/vga.c 的 vga_putchar 一樣的規矩：打到第 80 格就換行 */
static void put(char c) {
    changed |= 1u << cy;                          /* 游標原本在這一列 */
    switch (c) {
    case '\n': newline(); break;
    case '\r': cx = 0; break;
    case '\b': if (cx > 0) cx--; break;
    case '\t': cx = (cx + 8) & ~7; if (cx >= COLS) newline(); break;
    case '\f':
        for (int y = 0; y < ROWS; y++) clear_row(y);
        cx = cy = 0;
        break;
    default:
        cells[cy][cx++] = c;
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
        char line[COLS + 1];
        if (!(changed >> y & 1)) continue;
        for (int x = 0; x < COLS; x++) line[x] = cells[y][x] ? cells[y][x] : ' ';
        line[COLS] = 0;
        fill(&w.in, 0, y * GLYPH_H, COLS * GLYPH_W, GLYPH_H, PAPER);
        text(&w.in, w.font, 0, y * GLYPH_H, line, INK);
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
    for (int y = 0; y < ROWS; y++) clear_row(y);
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
            int c = key_char(&keys, &e);
            char byte = (char)c;
            if (c > 0) write(tty, &byte, 1);
        }
        for (int rounds = 0; p[0].ready && rounds < 8; rounds++) {   /* 一直印不停的程式，也要讓按鍵有機會進來 */
            int n = read(tty, buf, sizeof buf);
            if (n <= 0) return 0;
            for (int i = 0; i < n; i++) put(buf[i]);
            poll(p, 1, 0);
        }
    }
}
