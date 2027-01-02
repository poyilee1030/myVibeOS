/* =============================================================================
 * win.c — 在桌面上開視窗（Step 55）
 * ========================================================================== */
#include "win.h"

int win_open(struct win *w, const char *title) {
    struct event size;
    if (read(WIN_EVENTS, (char *)&size, sizeof size) != sizeof size || size.type != EV_SIZE) {
        return -1;                        /* 在 shell 直接打名字：fd 3 沒有開 */
    }
    int bytes = size.x * size.y * 4, at = mmap(WIN_PIXELS, bytes + FONT_BYTES, MAP_SHARED), mine = mmap(-1, bytes, 0);
    if (at < 0 || mine < 0) return -1;
    w->shared = (struct canvas){ (unsigned *)at, size.x, size.y, size.x };
    w->in = w->shared;
    w->in.at = (unsigned *)mine;
    w->font = (const unsigned char *)at + bytes;
    struct request r = { .type = REQ_TITLE };
    for (int i = 0; title[i] && i < (int)sizeof r.title - 1; i++) r.title[i] = title[i];
    write(WIN_REQUESTS, (char *)&r, sizeof r);
    return 0;
}

void win_show(struct win *w, int x, int y, int width, int height) {
    struct request r = { .type = REQ_SHOW, .x = (short)x, .y = (short)y, .w = (short)width, .h = (short)height };
    struct canvas part = w->shared, from = w->in;
    part.at += y * part.row + x;
    from.at += y * from.row + x;
    part.w = from.w = width;
    part.h = from.h = height;
    copy(&part, 0, 0, &from);
    write(WIN_REQUESTS, (char *)&r, sizeof r);
}

int win_event(struct event *e, int ms) {
    struct pollent p = { WIN_EVENTS, POLL_IN, 0 };
    if (poll(&p, 1, ms) <= 0) return 0;
    if (read(WIN_EVENTS, (char *)e, sizeof *e) <= 0) exit(0);
    return 1;
}
