/* =============================================================================
 * desk.c — DESK.ELF：疊起來的視窗（Step 54）
 * =============================================================================
 *  desk                一個終端機（Step 56）與一個時鐘
 *  desk 程式 程式…     每個程式一個視窗（Step 55）；要參數的寫「名字:參數」，例如 wintest:lie
 *  desk demo           三個示範的視窗，都是桌面自己畫的（Step 54）
 *  打字進最前面的那一個；按住標題列可以拖，右上角關閉
 *  F1 再開一個終端機，F2 再開一個時鐘；F12 離開；F5 從頭整張重畫一次，和畫面上的比，再把數字寫到標準輸出（給測試看，圖形模式時看不到）
 *
 *  【合成】每個視窗只畫自己的一塊記憶體（in），不知道自己有沒有被蓋住。疊的時候從最後面那個畫到最前面那個，
 *   後畫的蓋掉先畫的，游標最後。先在記憶體裡（back）疊好，再把疊好的抄到畫面上：
 *   直接疊在畫面上的話，看得到後面的視窗閃一下。
 *
 *  【只畫變過的地方】整張 1024×768 是 3 MB。誰變了就記下那個長方形（damage），所有的事件都看完才畫一次（paint）。
 *   疊一個長方形的做法和疊整張一樣，只是畫布換成那一塊：draw.c 本來就不畫到畫布外面，不用另外寫裁切。
 *
 *  【別的程式的視窗】（Step 55）約定在 win.h：像素放共用記憶體，事件與要求各走一條 pipe。對方可能當掉、亂說、不回答，所以
 *    它說「這一塊畫好了」，桌面才把那一塊抄進自己的 in。疊的時候只看 in：它畫到一半，或之後又亂寫，都看不到
 *    它說的長方形先切到它自己的視窗裡，再拿來用
 *    它不讀事件，pipe 滿了就把事件丟掉，不等它
 *    它那一頭的 pipe 關了（結束、當掉、被殺），視窗就拿掉；還在跑的也一起結束
 *
 *  【長方形】x、y 是左上角，含；x + w、y + h 是右下角，不含。全部的函式都用同一個規矩，才不會多一列、少一列。
 * ========================================================================== */
#include "draw.h"
#include "keys.h"
#include "ulib.h"
#include "win.h"

#define TITLE       20                            /* 標題列多高 */
#define MAX_WINDOWS 8
#define MAX_DIRTY   8
#define KEY_F1      0x3B
#define KEY_F2      0x3C
#define KEY_F5      0x3F
#define KEY_CAPS    0x3A
#define KEY_F12     0x58

struct rect { int x, y, w, h; };

struct window {
    int x, y;                                     /* 外框的左上角。可以在畫面外 */
    struct canvas in;                             /* 內容 */
    unsigned paper;
    int col, row;                                 /* 下一個字打在哪裡 */
    char title[24];
    int pid;                                      /* 在裡面畫圖的程式；0 = 桌面自己的示範視窗 */
    int events, requests;                         /* 事件寫到這裡、要求從這裡讀 */
    struct canvas shared;                         /* 它畫在這裡 */
    struct request req;                           /* 正在收的要求，收到幾個 byte 了：它可能一次只寫一半 */
    int have;
    char down[256];                               /* 它以為哪些鍵按著、左鍵按著嗎、Caps Lock 開著嗎（catch_up）*/
    int button, caps, behind;                     /* behind：還有沒補上的，在等它讀 */
};

static unsigned char font[FONT_BYTES];
static struct canvas screen, back;
static struct window windows[MAX_WINDOWS];
static struct window *order[MAX_WINDOWS];         /* 從最後面到最前面 */
static int count;
static int mx, my;
static struct window *dragged;                    /* 正在拖的；grab 是按下去的地方離它的左上角多遠 */
static int grab_x, grab_y;
static struct window *held;                       /* 在它的內容上按下去的：放開也要告訴它，不管滑鼠到哪裡了 */
static struct keys keys;
static char pressing[256];                        /* 現在真的按著的 */
static struct window *key_to[256];                /* 每個鍵是誰收到「按下」的：「放開」要給同一個，焦點換走了也一樣 */
static int pointer_moved;
static struct rect dirty[MAX_DIRTY];
static int dirties, painted, paints;              /* 抄了幾個像素到畫面上、分幾次（F5 之後重新算）*/

static int same(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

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
    text(c, font, x + 8, y + 744, "F1: terminal   F2: clock   F12: leave the desk", 0x80A0C0);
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

static void retitle(struct window *w, const char *title, int most) {
    int i = 0;
    for (; i < most && i < (int)sizeof w->title - 1 && title[i]; i++) w->title[i] = title[i];
    w->title[i] = 0;
}

static struct window *window_open(const char *title, int x, int y, int w, int h, unsigned paper) {
    struct window *new = windows;
    while (new < windows + MAX_WINDOWS && new->in.at) new++;
    if (new == windows + MAX_WINDOWS) return 0;
    int at = mmap(-1, w * h * 4, 0);
    if (at < 0) return 0;
    *new = (struct window){ .x = x, .y = y, .in = { (unsigned *)at, w, h, w }, .paper = paper };
    retitle(new, title, sizeof new->title);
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
    if (held == w) held = 0;
    for (i = 0; i < 256; i++) key_to[i] = key_to[i] == w ? 0 : key_to[i];
    if (w->pid) {                                 /* 只拿掉視窗的話，程式還在背景跑 */
        close(w->events);
        close(w->requests);
        kill(w->pid, SIGKILL);
        wait(w->pid, 0);
        munmap((int)w->shared.at);
    }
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

/* ---- 別的程式（Step 55）---- */

/* 給它一件事。pipe 滿了（它很久沒有讀）就不給，回 0：一個程式卡住，不能讓整個桌面等它。它不收事件了也算給了 */
static int tell(struct window *w, int type, int code, int x, int y) {
    struct event e = { (unsigned short)type, (unsigned short)code, (short)x, (short)y };
    struct pollent p = { w->events, POLL_OUT, 0 };
    if (w->pid && poll(&p, 1, 0) != 1) return 0;
    if (w->pid) write(w->events, (char *)&e, sizeof e);
    return 1;
}

static int modifier(int code) { return code == 0x2A || code == 0x36 || code == 0x1D || code == 0x9D; }   /* 左右 Shift、左右 Ctrl */

/* 它以為的和真的哪裡不一樣，補給它。移動和按下可以丟，這幾件不行：
 *  放開（不然它以為一直按著）；Shift 與 Ctrl（在別的視窗按住，再點到它這裡打字，也要是大寫）；Caps Lock。
 *  還是塞不下就記著，等它讀了（主迴圈的 POLL_OUT）再補 */
static void catch_up(struct window *w) {
    w->behind = 0;
    if (!w->pid) return;
    if (w->button && held != w) {
        if (tell(w, EV_BUTTON, 0, EV_UP, 0)) w->button = 0;
        else                                 w->behind = 1;
    }
    if (!w->behind && w->caps != keys.caps) {
        if (tell(w, EV_KEY, KEY_CAPS, EV_DOWN, 0)) w->caps = keys.caps, w->down[KEY_CAPS] = 1;
        else                                       w->behind = 1;
    }
    for (int c = 0; c < 256 && !w->behind; c++) {
        int is = modifier(c) ? pressing[c] : key_to[c] == w;
        if (is == w->down[c] || (is && !modifier(c))) continue;
        if (tell(w, EV_KEY, c, is ? EV_DOWN : EV_UP, 0)) w->down[c] = (char)is;
        else                                             w->behind = 1;
    }
}

static void catch_up_all(void) {
    for (int i = 0; i < count; i++) catch_up(order[i]);
}

static void tell_pointer(struct window *w) { tell(w, EV_MOVE, 0, mx - w->x - 1, my - w->y - TITLE); }

/* 子行程：三個 fd 搬到約定的號碼，其他的全部關掉。別的視窗的 pipe 沒關的話，那個程式結束了，我們也等不到檔尾。
 *  先搬到後面再搬回來：現在的號碼可能剛好就是 3、4、5 */
static void become(char *name, int events, int requests, int pixels) {
    char path[16] = "/", *args[3] = { name, 0, 0 };
    int n = 1;
    for (char *s = name; *s; s++) {
        if (*s == ':') {
            *s = 0;
            args[1] = s + 1;
            break;
        }
        if (n < 9) path[n++] = *s >= 'a' && *s <= 'z' ? (char)(*s - 32) : *s;
    }
    for (int i = 0; i < 5; i++) path[n + i] = ".ELF"[i];
    dup2(events, 29);
    dup2(requests, 30);
    dup2(pixels, 31);
    for (int fd = 3; fd < 29; fd++) close(fd);
    for (int i = 0; i < 3; i++) {
        dup2(29 + i, 3 + i);
        close(29 + i);
    }
    signal(SIGPIPE, SIG_DFL);
    execv(path, args);
    exit(1);                                      /* 沒有這個程式：桌面讀到檔尾，視窗就不見了 */
}

static int is_term(const char *name) {            /* 不管大小寫；冒號後面是給它的參數 */
    for (const char *t = "term"; *t; t++, name++) if ((*name | 32) != *t) return 0;
    return !*name || *name == ':';
}

/* 在 (x, y)；x 是負的就自己排：每個往右下移一點，不要完全蓋住，也不要放到畫面外 */
static void launch(const char *name, int x, int y) {
    static int nth;                               /* 第幾個開的 */
    int term = is_term(name), w = term ? 80 * GLYPH_W : 200, h = term ? 25 * GLYPH_H : 160, bytes = w * h * 4, ev[2] = { -1, -1 }, rq[2];
    int pixels = shm(bytes + FONT_BYTES), at = pixels < 0 ? pixels : mmap(pixels, bytes + FONT_BYTES, MAP_SHARED);
    if (x < 0) {
        x = min(60 + nth % 6 * 120, screen.w - w - 2);
        y = min(60 + nth % 6 * 60, screen.h - h - TITLE - 1);
    }
    struct window *new = at < 0 ? 0 : window_open(name, x, y, w, h, term ? 0 : 0xFFFFFF);
    if (new && pipe(ev) == 0 && pipe(rq) == 0) {
        nth++;
        new->shared = (struct canvas){ (unsigned *)at, w, h, w };
        for (int i = 0; i < FONT_BYTES; i++) ((unsigned char *)at)[bytes + i] = font[i];
        new->events = ev[1];
        new->requests = rq[0];
        new->pid = fork();
        if (new->pid == 0) {
            char mine[32];
            int i = 0;
            for (; name[i] && i < (int)sizeof mine - 1; i++) mine[i] = name[i];
            mine[i] = 0;
            become(mine, ev[0], rq[1], pixels);
        }
        close(ev[0]);                             /* 給它的那一端，自己手上不能留：留著就永遠等不到檔尾 */
        close(rq[1]);
        close(pixels);                            /* 映射還在 */
        if (new->pid > 0) tell(new, EV_SIZE, 0, w, h);
        else              new->pid = -1;          /* fork 不出來：和程式一開始就結束一樣，等一下讀到檔尾就拿掉 */
        catch_up(new);                            /* 一開始就按著的 Shift、開著的 Caps Lock */
        return;
    }
    puts("desk: cannot open another window\n");
    if (new) window_close(new);
    close(ev[0]);                                 /* 只開成一條的話。還沒開的是 -1：-EBADF，沒關係 */
    close(ev[1]);
    if (at >= 0) munmap(at);
    if (pixels >= 0) close(pixels);
}

static void serve(struct window *w) {
    int n = read(w->requests, (char *)&w->req + w->have, sizeof w->req - w->have);
    if (n <= 0) {
        window_close(w);
        return;
    }
    w->have += n;
    if (w->have < (int)sizeof w->req) return;
    w->have = 0;
    const struct request *q = &w->req;
    if (q->type == REQ_SHOW) {
        struct rect r = common((struct rect){ q->x, q->y, q->w, q->h }, (struct rect){ 0, 0, w->in.w, w->in.h });   /* 它說什麼都好，只抄它自己視窗裡的 */
        if (!r.w) return;
        copy(&(struct canvas){ w->in.at + r.y * w->in.row + r.x, r.w, r.h, w->in.row }, 0, 0,
             &(struct canvas){ w->shared.at + r.y * w->shared.row + r.x, r.w, r.h, w->shared.row });
        damage((struct rect){ w->x + 1 + r.x, w->y + TITLE + r.y, r.w, r.h });
    } else if (q->type == REQ_TITLE) {
        retitle(w, q->title, sizeof q->title);    /* 不一定有結尾的 0 */
        damage(outer(w));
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
    pointer_moved = 1;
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
    } else if (w->pid) {
        held = w;
        tell_pointer(w);                          /* 先說在哪裡，再說按下去了 */
        if (!w->behind && tell(w, EV_BUTTON, 0, EV_DOWN, 0)) w->button = 1;
    }
}

static void released(void) {
    dragged = 0;
    if (held) tell_pointer(held);
    held = 0;
    catch_up_all();
}

/* 按下給最前面的；重送與放開給當初收到按下的那一個。Shift、Ctrl、Caps Lock 每個人都要知道 */
static void key(const struct event *e, int c) {
    int code = e->code & 255;
    struct window *w = e->x == EV_DOWN ? front() : key_to[code];
    pressing[code] = e->x != EV_UP;
    if (modifier(code) || code == KEY_CAPS) w = 0;
    else                                    key_to[code] = e->x == EV_UP ? 0 : w;
    catch_up_all();
    if (!w || e->x == EV_UP) return;
    if (!w->pid) {
        if (c > 0) type(w, c);
    } else if (!w->behind && (e->x == EV_DOWN || w->down[code]) && tell(w, EV_KEY, code, e->x, 0)) {
        w->down[code] = 1;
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

/* 先看按鍵與滑鼠，全部看完；拖的時候排了十次移動，只要最後的位置。回 1 = 要離開了 */
static int input(int fd) {
    struct event e[16];
    int n = read(fd, (char *)e, sizeof e);
    for (int i = 0; i < n / (int)sizeof e[0]; i++) {
        char bytes[KEY_BYTES];
        int c = key_bytes(&keys, &e[i], bytes) == 1 ? bytes[0] : -1, down = e[i].x == EV_DOWN;   /* 桌面自己的便條紙不認得方向鍵 */
        if (e[i].type == EV_MOVE) {
            moved(e[i].x, e[i].y);
        } else if (e[i].type == EV_BUTTON && e[i].code == 0) {
            if (down) pressed();
            else      released();
        } else if (e[i].type == EV_KEY && e[i].code == KEY_F12) {
            if (down) return 1;
        } else if (e[i].type == EV_KEY && e[i].code == KEY_F1) {
            if (down) launch("term", -1, 0);
        } else if (e[i].type == EV_KEY && e[i].code == KEY_F2) {
            if (down) launch("clock", -1, 0);
        } else if (e[i].type == EV_KEY && e[i].code == KEY_F5) {
            if (down) {
                paint();                          /* 前面的事先畫完，才能比 */
                check();
            }
        } else if (e[i].type == EV_KEY) {
            key(&e[i], c);
        }
    }
    struct window *w = held ? held : front();
    if (pointer_moved && w && w->pid && !dragged && (held || (at_pointer() == w && my >= w->y + TITLE))) tell_pointer(w);
    pointer_moved = 0;
    return n < 0;
}

int main(int argc, char **argv) {
    struct screeninfo info;
    int fd = screen_open(&info, font), bytes = (int)(info.height * info.row_bytes);
    int at = fd < 0 ? fd : mmap(fd, bytes, MAP_SHARED), at2 = at < 0 ? at : mmap(-1, bytes, 0);
    if (at2 < 0) {
        number("desk: cannot open the screen: ", at2);
        puts("\n");
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);                     /* 寫給剛剛結束的程式：拿到 -EPIPE 就好，不要跟著死 */
    screen = (struct canvas){ (unsigned *)at, (int)info.width, (int)info.height, (int)info.row_bytes / 4 };
    back = screen;
    back.at = (unsigned *)at2;
    mx = screen.w / 2;
    my = screen.h / 2;
    damage((struct rect){ 0, 0, screen.w, screen.h });
    if (argc > 1 && same(argv[1], "demo")) {
        if (!window_open("Red", 100, 100, 300, 200, 0xE08080) || !window_open("Green", 250, 200, 300, 200, 0x80D080) ||
            !window_open("Blue", 400, 300, 300, 200, 0x80A0F0)) {
            puts("desk: no memory for the windows\n");
            return 1;
        }
    } else {
        for (int i = 1; i < argc; i++) launch(argv[i], -1, 0);
        if (argc == 1) {
            launch("clock", 780, 60);
            launch("term", 60, 200);              /* 後開的在最前面：一開始就能打字 */
        }
    }
    paint();
    puts("desk: ready\n");
    for (int leave = 0; !leave; paint()) {        /* 全部看完才畫 */
        struct pollent p[1 + 2 * MAX_WINDOWS] = { { fd, POLL_IN, 0 } };
        struct window *who[1 + 2 * MAX_WINDOWS];
        int n = 1;
        for (struct window *w = windows; w < windows + MAX_WINDOWS; w++) {
            if (!w->in.at || !w->pid) continue;
            who[n] = w;
            p[n++] = (struct pollent){ w->requests, POLL_IN, 0 };
        }
        int readers = n;
        for (int i = 1; i < readers; i++) {
            if (!who[i]->behind) continue;
            who[n] = who[i];
            p[n++] = (struct pollent){ who[i]->events, POLL_OUT, 0 };
        }
        if (poll(p, n, -1) < 0) continue;
        for (int i = readers; i < n; i++) {
            if (p[i].ready) catch_up(who[i]);
        }
        for (int i = 1; i < readers; i++) {       /* 先看程式的，再看鍵盤滑鼠的：反過來的話，鍵盤剛關掉的視窗還在清單裡 */
            if (p[i].ready) serve(who[i]);
        }
        if (p[0].ready) leave = input(fd);
    }
    while (count) window_close(front());
    return 0;
}
