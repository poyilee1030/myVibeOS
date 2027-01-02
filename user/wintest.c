/* =============================================================================
 * wintest.c — WINTEST.ELF：不乖的視窗（Step 55）。桌面不能因為它們壞掉
 * =============================================================================
 *  desk wintest        好的：把收到的最後一件事寫在視窗裡
 *  desk wintest:lie    說的長方形是亂的、種類不認得、一次只寫半個要求，正常畫一次之後又偷改，再把事件的那一端關掉
 *  desk wintest:deaf   從來不讀事件
 *  desk wintest:slow   忙了四秒才開始讀事件，再說它以為哪些鍵還按著
 *  desk wintest:crash  畫到一半就當掉
 *  desk wintest:hide   關掉要求的那一端，自己還在跑
 * ========================================================================== */
#include "win.h"

static int same(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

static void line(struct win *w, const char *s) {
    fill(&w->in, 0, 0, w->in.w, w->in.h, 0xC0C0C0);
    text(&w->in, w->font, 8, 8, s, 0x000000);
    win_show(w, 0, 0, w->in.w, w->in.h);
}

static char *number(char *at, int v) {
    char buf[12];
    for (int i = int_text(v, buf, sizeof buf); i < (int)sizeof buf; i++) *at++ = buf[i];
    return at;
}

static void describe(char *s, const struct event *e) {
    static const char *const what[4] = { "?", "key ", "button ", "move " };
    const char *t = what[e->type & 3];
    while (*t) *s++ = *t++;
    if (e->type != EV_MOVE) {
        s = number(s, e->code);
        *s++ = ' ';
    }
    s = number(s, e->x);
    if (e->type == EV_MOVE) {
        *s++ = ' ';
        s = number(s, e->y);
    }
    *s = 0;
}

static void put(char **at, const char *s, int v) {
    while (*s) *(*at)++ = *s++;
    *at = number(*at, v);
}

/* 四秒的事件排滿了 pipe：放開、Caps Lock、Shift 一件都不能少 */
static void slow(struct win *w) {
    static char down[256];
    int button = 0, caps = 0, shift = 0;
    sleep(4000);
    for (struct event e; ; ) {
        int held = button, more = win_event(&e, 200);
        if (more && e.type == EV_BUTTON) button = e.x == EV_DOWN;
        if (more && e.type == EV_KEY) {
            down[e.code & 255] = e.x != EV_UP;
            caps ^= e.code == 0x3A && e.x == EV_DOWN;
            shift += e.code == 0x2A && e.x == EV_DOWN;
        }
        for (int i = 0; i < 256; i++) held += down[i];
        char s[60], *at = s;
        put(&at, "held ", held);
        put(&at, " caps ", caps);
        put(&at, " shift ", shift);
        *at = 0;
        if (!more) line(w, s);
    }
}

int main(int argc, char **argv) {
    const char *how = argc > 1 ? argv[1] : "";
    struct win w;
    if (win_open(&w, argc > 1 ? how : "Wintest") != 0) {
        puts("wintest: open it on the desk: desk wintest\n");
        return 1;
    }
    line(&w, same(how, "") ? "ready" : how);
    if (same(how, "crash")) {
        sleep(300);
        fill(&w.shared, 0, 0, w.in.w, w.in.h / 2, 0xFF0000);   /* 沒有說「畫好了」：這一半不應該出現在畫面上 */
        *(volatile int *)16 = 1;
    }
    if (same(how, "lie")) {
        static const short bad[][5] = {
            { REQ_SHOW, -30000, -30000, 32767, 32767 }, { REQ_SHOW, 30000, 30000, 32767, 32767 }, { REQ_SHOW, 0, 0, -1, -1 },
            { REQ_SHOW, 10, 10, 30000, 1 }, { REQ_SHOW, -5, 32767, 10, 32767 }, { 77, 1, 2, 3, 4 }, { -1, 0, 0, 0, 0 },
        };
        struct request r;
        for (int i = 0; i < (int)(sizeof bad / sizeof bad[0]); i++) {
            r = (struct request){ bad[i][0], bad[i][1], bad[i][2], bad[i][3], bad[i][4], "" };
            write(WIN_REQUESTS, (char *)&r, sizeof r);
        }
        r = (struct request){ .type = REQ_TITLE };
        for (int i = 0; i < (int)sizeof r.title; i++) r.title[i] = '!';   /* 沒有結尾的 0 */
        write(WIN_REQUESTS, (char *)&r, 7);
        sleep(100);
        write(WIN_REQUESTS, (char *)&r + 7, sizeof r - 7);
        line(&w, "still here");
        sleep(100);
        fill(&w.shared, 0, 0, w.in.w, w.in.h, 0xFF0000);       /* 說過「畫好了」之後又偷改：桌面不看，就不會出現 */
        close(WIN_EVENTS);                                     /* 桌面再寫事件給它，會拿到 -EPIPE */
    }
    if (same(how, "slow")) slow(&w);
    if (same(how, "hide")) close(WIN_REQUESTS);
    while (same(how, "deaf") || same(how, "hide") || same(how, "lie")) sleep(1000);
    for (;;) {
        struct event e;
        char s[40];
        win_event(&e, -1);
        describe(s, &e);
        line(&w, s);
    }
}
