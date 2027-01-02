/* =============================================================================
 * desk.c — DESK.ELF：疊起來的視窗（Step 54）
 * =============================================================================
 *  desk          開三個示範的視窗。打字進最前面的那一個；按住標題列可以拖，右上角關閉
 *  F12 離開；F5 從頭整張重畫一次，和畫面上的比，再把數字寫到標準輸出（給測試看，圖形模式時看不到）
 *
 *  【合成】每個視窗只畫自己的一塊記憶體（in），不知道自己有沒有被蓋住。疊的時候從最後面那個畫到最前面那個，
 *   後畫的蓋掉先畫的，游標最後。先在記憶體裡（back）疊好，再把疊好的抄到畫面上：
 *   直接疊在畫面上的話，看得到後面的視窗閃一下。
 *
 *  【只畫變過的地方】整張 1024×768 是 3 MB。誰變了就記下那個長方形（damage），所有的事件都看完才畫一次（paint）。
 *   疊一個長方形的做法和疊整張一樣，只是畫布換成那一塊：draw.c 本來就不畫到畫布外面，不用另外寫裁切。
 *
 *  【長方形】x、y 是左上角，含；x + w、y + h 是右下角，不含。全部的函式都用同一個規矩，才不會多一列、少一列。
 * ========================================================================== */
#include "draw.h"
#include "keys.h"
#include "ulib.h"

#define TITLE       20                            /* 標題列多高 */
#define MAX_WINDOWS 8
#define MAX_DIRTY   8
#define KEY_F5      0x3F
#define KEY_F12     0x58

struct rect { int x, y, w, h; };

struct window {
    int x, y;                                     /* 外框的左上角。可以在畫面外 */
    struct canvas in;                             /* 內容 */
    unsigned paper;
    int col, row;                                 /* 下一個字打在哪裡 */
    char title[24];
};

static unsigned char font[FONT_BYTES];
static struct canvas screen, back;
static struct window windows[MAX_WINDOWS];
static struct window *order[MAX_WINDOWS];         /* 從最後面到最前面 */
static int count;
static int mx, my;
static struct window *dragged;                    /* 正在拖的；grab 是按下去的地方離它的左上角多遠 */
static int grab_x, grab_y;
static struct rect dirty[MAX_DIRTY];
static int dirties, painted, paints;              /* 抄了幾個像素到畫面上、分幾次（F5 之後重新算）*/

/* ---- 長方形 ---- */
static int min(int a, int b) { return a < b ? a : b; }
static int max(int a, int b) { return a > b ? a : b; }
static int area(struct rect r) { return r.w * r.h; }

static struct rect common(struct rect a, struct rect b) {     /* 兩個都有的部分；沒有的話 w 是 0 */
    int x = max(a.x, b.x), y = max(a.y, b.y);
    int w = min(a.x + a.w, b.x + b.w) - x, h = min(a.y + a.h, b.y + b.h) - y;
    return w > 0 && h > 0 ? (struct rect){ x, y, w, h } : (struct rect){ 0, 0, 0, 0 };
}

static struct rect around(struct rect a, struct rect b) {     /* 剛好包住兩個 */
    int x = min(a.x, b.x), y = min(a.y, b.y);
    return (struct rect){ x, y, max(a.x + a.w, b.x + b.w) - x, max(a.y + a.h, b.y + b.h) - y };
}

static int inside(struct rect r, int x, int y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

static struct rect outer(const struct window *w)   { return (struct rect){ w->x, w->y, w->in.w + 2, w->in.h + TITLE + 1 }; }
static struct rect closer(const struct window *w)  { return (struct rect){ w->x + w->in.w + 2 - TITLE, w->y, TITLE, TITLE }; }
static struct rect pointed(void)                   { return (struct rect){ mx, my, POINTER_W, POINTER_H }; }

/* ---- 變過的地方 ---- */

/* 包住兩個的那一塊不比兩個加起來大，就併成一個：拖視窗時，舊的位置與新的位置幾乎疊在一起，分開畫等於畫兩次。
 *  併完之後可能又能和別的併，所以從頭再看。格子用完了就不管大小，全部併成一個 */
static void damage(struct rect r) {
    int full = dirties == MAX_DIRTY;              /* 先記下來：併掉一個就不是 8 了 */
    r = common(r, (struct rect){ 0, 0, screen.w, screen.h });
    if (!r.w) return;
    for (int i = 0; i < dirties; i++) {
        struct rect both = around(dirty[i], r);
        if (area(both) <= area(dirty[i]) + area(r) || full) {
            r = both;
            dirty[i] = dirty[--dirties];
            i = -1;
        }
    }
    dirty[dirties++] = r;
}

/* ---- 疊 ---- */
static void wallpaper(const struct canvas *c, int x, int y) {     /* (x, y)：整個畫面的左上角在這塊畫布的哪裡 */
    fill(c, 0, 0, c->w, c->h, 0x204060);
    for (int j = 8 + y; j < c->h; j += 16) {
        for (int i = 8 + x; i < c->w; i += 16) fill(c, i, j, 2, 2, 0x305878);
    }
    text(c, font, x + 8, y + 744, "F12: leave the desk", 0x80A0C0);
}

static void frame(const struct canvas *c, int x, int y, const struct window *w, int front) {
    int width = w->in.w + 2, height = w->in.h + TITLE + 1;
    fill(c, x, y, width, height, 0x101010);
    fill(c, x + 1, y + 1, width - 2, TITLE - 1, front ? 0x3060C0 : 0x707070);
    text(c, font, x + 6, y + 2, w->title, 0xFFFFFF);
    text(c, font, x + width - 14, y + 2, "x", 0xFFFFFF);
    copy(c, x + 1, y + TITLE, &w->in);
}

/* 把 r 這一塊疊到 to 上面。to 和畫面一樣大 */
static void compose(const struct canvas *to, struct rect r) {
    struct canvas c = { to->at + r.y * to->row + r.x, r.w, r.h, to->row };
    wallpaper(&c, -r.x, -r.y);
    for (int i = 0; i < count; i++) {
        if (common(outer(order[i]), r).w) frame(&c, order[i]->x - r.x, order[i]->y - r.y, order[i], i == count - 1);
    }
    pointer(&c, mx - r.x, my - r.y);
}

static void paint(void) {
    paints += dirties > 0;
    for (int i = 0; i < dirties; i++) {
        struct rect r = dirty[i];
        compose(&back, r);
        copy(&screen, r.x, r.y, &(struct canvas){ back.at + r.y * back.row + r.x, r.w, r.h, back.row });
        painted += area(r);
    }
    dirties = 0;
}

/* ---- 視窗 ---- */
static struct window *front(void) { return count ? order[count - 1] : 0; }

static void raise(struct window *w) {
    int i = 0;
    while (order[i] != w) i++;
    if (i == count - 1) return;
    damage(outer(front()));                       /* 原本最前面的：標題列換顏色 */
    for (; i < count - 1; i++) order[i] = order[i + 1];
    order[i] = w;
    damage(outer(w));
}

static struct window *window_open(const char *title, int x, int y, int w, int h, unsigned paper) {
    struct window *new = windows;
    while (new < windows + MAX_WINDOWS && new->in.at) new++;
    if (new == windows + MAX_WINDOWS) return 0;
    int at = mmap(-1, w * h * 4, 0);
    if (at < 0) return 0;
    *new = (struct window){ .x = x, .y = y, .in = { (unsigned *)at, w, h, w }, .paper = paper };
    for (int i = 0; title[i] && i < (int)sizeof new->title - 1; i++) new->title[i] = title[i];
    fill(&new->in, 0, 0, w, h, paper);
    if (front()) damage(outer(front()));
    order[count++] = new;
    damage(outer(new));
    return new;
}

static void window_close(struct window *w) {
    int i = 0;
    while (order[i] != w) i++;
    damage(outer(w));
    for (count--; i < count; i++) order[i] = order[i + 1];
    if (front()) damage(outer(front()));          /* 換它在最前面 */
    if (dragged == w) dragged = 0;
    munmap((int)w->in.at);
    w->in.at = 0;
}

/* 滑鼠底下是哪一個：從最前面找起，和疊的順序相反 */
static struct window *at_pointer(void) {
    for (int i = count - 1; i >= 0; i--) {
        if (inside(outer(order[i]), mx, my)) return order[i];
    }
    return 0;
}

/* 示範的視窗會做的事：把字打在自己裡面 */
static void type(struct window *w, int c) {
    int cols = (w->in.w - 16) / GLYPH_W, rows = (w->in.h - 16) / GLYPH_H;
    char s[2] = { (char)c, 0 };
    int erase = c == '\b' && w->col > 0;
    w->col -= erase;
    int x = 8 + w->col * GLYPH_W, y = 8 + w->row * GLYPH_H;
    if (c >= ' ' || erase) fill(&w->in, x, y, GLYPH_W, GLYPH_H, w->paper);      /* Tab、Esc 沒有字：別把那一格擦掉 */
    if (c >= ' ') {
        text(&w->in, font, x, y, s, 0x000000);
        w->col++;
    }
    damage((struct rect){ w->x + 1 + x, w->y + TITLE + y, GLYPH_W, GLYPH_H });
    if (c == '\n' || w->col == cols) {
        w->col = 0;
        w->row = (w->row + 1) % rows;             /* 到底了就從上面蓋過去 */
    }
}

/* ---- 事件 ---- */
static void moved(int dx, int dy) {
    damage(pointed());
    mx = min(max(mx + dx, 0), screen.w - 1);
    my = min(max(my + dy, 0), screen.h - 1);
    damage(pointed());
    if (dragged) {                                /* 位置從滑鼠算，不是加上 dx：滑鼠停在邊上的時候，視窗也要停 */
        damage(outer(dragged));
        dragged->x = mx - grab_x;
        dragged->y = my - grab_y;
        damage(outer(dragged));
    }
}

static void pressed(void) {
    struct window *w = at_pointer();
    if (!w) return;
    raise(w);
    if (inside(closer(w), mx, my)) {
        window_close(w);
    } else if (my < w->y + TITLE) {
        dragged = w;
        grab_x = mx - w->x;
        grab_y = my - w->y;
    }
}

static void number(const char *before, int v) {
    puts(before);
    putd(v);
}

/* F5：畫面上的是一塊一塊補出來的。從頭整張疊一次，每一個像素都要一樣 */
static void check(void) {
    int at = mmap(-1, screen.h * screen.row * 4, 0), wrong = 0;
    if (at < 0) {
        number("desk: no memory to check: ", at);
        puts("\n");
        return;
    }
    struct canvas all = { (unsigned *)at, screen.w, screen.h, screen.row };
    compose(&all, (struct rect){ 0, 0, screen.w, screen.h });
    for (int y = 0; y < screen.h; y++) {
        for (int x = 0; x < screen.w; x++) wrong += all.at[y * all.row + x] != screen.at[y * screen.row + x];
    }
    munmap(at);
    number("desk: ", count);
    puts(" windows, front ");
    puts(front() ? front()->title : "(none)");
    if (front()) {
        number(" at ", front()->x);
        number(" ", front()->y);
    }
    number("; pointer ", mx);
    number(" ", my);
    number("; ", painted);
    number(" pixels in ", paints);
    puts(" paints; ");
    if (wrong) putd(wrong);
    puts(wrong ? " pixels WRONG" : "same as drawn from scratch");
    static int before;                            /* 和上一次按 F5 比：拖來拖去不應該用掉更多記憶體 */
    struct sysinfo info;
    sysinfo(&info);
    if (before > (int)info.free_frames) number("; pages used since the last check: ", before - (int)info.free_frames);
    before = (int)info.free_frames;
    puts("\n");
    painted = paints = 0;
}

int main(void) {
    struct screeninfo info;
    struct event e[16];
    struct keys keys = { 0, 0, 0 };
    int fd = screen_open(&info, font), bytes = (int)(info.height * info.row_bytes);
    int at = fd < 0 ? fd : mmap(fd, bytes, MAP_SHARED), at2 = at < 0 ? at : mmap(-1, bytes, 0);
    if (at2 < 0) {
        number("desk: cannot open the screen: ", at2);
        puts("\n");
        return 1;
    }
    screen = (struct canvas){ (unsigned *)at, (int)info.width, (int)info.height, (int)info.row_bytes / 4 };
    back = screen;
    back.at = (unsigned *)at2;
    mx = screen.w / 2;
    my = screen.h / 2;
    if (!window_open("Red", 100, 100, 300, 200, 0xE08080) || !window_open("Green", 250, 200, 300, 200, 0x80D080) ||
        !window_open("Blue", 400, 300, 300, 200, 0x80A0F0)) {
        puts("desk: no memory for the windows\n");
        return 1;
    }
    damage((struct rect){ 0, 0, screen.w, screen.h });
    paint();
    puts("desk: ready\n");
    for (;;) {
        int n = read(fd, (char *)e, sizeof e);
        if (n < 0) return 1;
        for (int i = 0; i < n / (int)sizeof e[0]; i++) {
            int c = key_char(&keys, &e[i]), down = e[i].x == EV_DOWN;
            if (e[i].type == EV_MOVE) {
                moved(e[i].x, e[i].y);
            } else if (e[i].type == EV_BUTTON && e[i].code == 0) {
                if (down) pressed();
                else      dragged = 0;
            } else if (e[i].type == EV_KEY && down && e[i].code == KEY_F12) {
                return 0;
            } else if (e[i].type == EV_KEY && down && e[i].code == KEY_F5) {
                paint();                          /* 前面的事先畫完，才能比 */
                check();
            } else if (c > 0 && front()) {
                type(front(), c);
            }
        }
        paint();                                  /* 全部看完才畫：拖的時候排了十次移動，只要畫最後的位置 */
    }
}
