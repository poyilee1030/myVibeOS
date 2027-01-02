/* =============================================================================
 * paint.c — PAINT.ELF：按著左鍵畫線（Step 53）
 * =============================================================================
 *  1–6 換顏色，c 清掉，q 或 Esc 結束。p 把「游標在哪裡、收到幾件事」寫到標準輸出：圖形模式時看不到，序列埠上看得到。
 *  paint stuck   fork 一個，兩個都不讀事件也不結束：拿來試 Ctrl+Alt+Backspace
 *
 *  【滑鼠游標】沒有人替我們畫。移走之前把底下的像素放回去，畫圖之前也要先拿開，不然會畫在游標上面，
 *   下次移走時又被蓋回舊的。
 * ========================================================================== */
#include "draw.h"
#include "ulib.h"

static unsigned char font[FONT_BYTES];
static struct canvas screen;
static int mx, my;                                 /* 游標的尖端 */

#define CURSOR_W 8
#define CURSOR_H 12
static const unsigned char arrow[CURSOR_H] = { 0x80, 0xC0, 0xE0, 0xF0, 0xF8, 0xFC, 0xFE, 0xF0, 0xD8, 0x98, 0x0C, 0x0C };
static unsigned under[CURSOR_H][CURSOR_W];

static void cursor(int show) {
    for (int j = 0; j < CURSOR_H && my + j < screen.h; j++) {
        for (int i = 0; i < CURSOR_W && mx + i < screen.w; i++) {
            unsigned *p = &screen.at[(my + j) * screen.row + mx + i];
            if (!show) {
                *p = under[j][i];
            } else {
                under[j][i] = *p;
                if (arrow[j] & 0x80 >> i) *p = 0xFFFFFF;
            }
        }
    }
}

static int clamp(int v, int most) { return v < 0 ? 0 : v > most ? most : v; }
static int abs(int v) { return v < 0 ? -v : v; }

/* 從 (x0, y0) 到 (x1, y1)，3×3 的筆。兩次回報之間滑鼠可能跳了一百個像素，只畫兩個點的話中間是空的 */
static void line(int x0, int y0, int x1, int y1, unsigned color) {
    int dx = abs(x1 - x0), dy = abs(y1 - y0), steps = dx > dy ? dx : dy;
    for (int i = 0; i <= steps; i++) {
        int x = steps ? x0 + (x1 - x0) * i / steps : x0, y = steps ? y0 + (y1 - y0) * i / steps : y0;
        fill(&screen, x - 1, y - 1, 3, 3, color);
    }
}

static void clear(void) {
    fill(&screen, 0, 0, screen.w, screen.h, 0x202040);
    text(&screen, font, 8, 8, "left button: draw   1-6: colour   c: clear   q: quit", 0xA0A0C0);
}

int main(int argc, char **argv) {
    static const unsigned colors[6] = { 0xFFFFFF, 0xFF4040, 0x40FF40, 0x4080FF, 0xFFFF40, 0xFF40FF };
    struct screeninfo info;
    struct event e[16];
    unsigned color = colors[0];
    int fd = screen_open(&info, font);
    int at = fd < 0 ? fd : mmap(fd, (int)(info.height * info.row_bytes), MAP_SHARED);
    if (at < 0) {
        puts("paint: cannot open the screen: ");
        putd(at);
        puts("\n");
        return 1;
    }
    (void)argv;
    screen = (struct canvas){ (unsigned *)at, (int)info.width, (int)info.height, (int)info.row_bytes / 4 };
    clear();
    puts("paint: ready\n");
    if (argc > 1) {                                /* 兩個行程都拿著畫面、都不理人 */
        fork();
        for (;;) { }
    }
    mx = screen.w / 2;
    my = screen.h / 2;
    cursor(1);
    int drawing = 0, keys = 0, ups = 0;
    for (;;) {
        int n = read(fd, (char *)e, sizeof e);
        if (n < 0) return 1;
        cursor(0);
        for (int i = 0; i < n / (int)sizeof e[0]; i++) {
            if (e[i].type == EV_MOVE) {
                int x = clamp(mx + e[i].x, screen.w - 1), y = clamp(my + e[i].y, screen.h - 1);
                if (drawing) line(mx, my, x, y, color);
                mx = x;
                my = y;
            } else if (e[i].type == EV_BUTTON && e[i].code == 0) {
                drawing = e[i].x == EV_DOWN;
                if (drawing) line(mx, my, mx, my, color);
            } else if (e[i].type == EV_KEY && e[i].x == EV_UP) {
                ups++;
            } else if (e[i].type == EV_KEY && e[i].x == EV_DOWN) {
                int k = e[i].code;
                keys++;
                if (k >= 2 && k <= 7) color = colors[k - 2];     /* scancode：1 是 2 號 */
                if (k == 0x2E) clear();
                if (k == 0x10 || k == 1) return 0;
                if (k == 0x19) {
                    puts("paint: at ");
                    putd(mx);
                    puts(" ");
                    putd(my);
                    puts(", keys down ");
                    putd(keys - 1);
                    puts(", up ");
                    putd(ups);
                    puts("\n");
                }
            }
        }
        cursor(1);
    }
}
