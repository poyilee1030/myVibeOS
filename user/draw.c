/* =============================================================================
 * draw.c — 在一塊像素上畫長方形與字（Step 52）
 * ========================================================================== */
#include "draw.h"

void fill(const struct canvas *c, int x, int y, int w, int h, unsigned color) {
    int x1 = x + w < c->w ? x + w : c->w, y1 = y + h < c->h ? y + h : c->h;   /* 右下角（不含）*/
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    for (; y < y1; y++) {
        unsigned *p = c->at + y * c->row;
        for (int i = x; i < x1; i++) p[i] = color;
    }
}

/* 一個字是 16 個 byte，一個 byte 是一列 8 個點，最左邊的點在 bit 7 */
static void glyph(const struct canvas *c, const unsigned char *rows, int x, int y, unsigned color) {
    for (int j = 0; j < GLYPH_H; j++) {
        if (y + j < 0 || y + j >= c->h) continue;
        unsigned *p = c->at + (y + j) * c->row;
        for (int i = 0; i < GLYPH_W; i++) {
            if ((rows[j] & 0x80 >> i) && x + i >= 0 && x + i < c->w) p[x + i] = color;
        }
    }
}

void text(const struct canvas *c, const unsigned char *font, int x, int y, const char *s, unsigned color) {
    for (; *s; s++, x += GLYPH_W) glyph(c, font + (unsigned char)*s * GLYPH_H, x, y, color);
}

void copy(const struct canvas *to, int x, int y, const struct canvas *from) {
    int i0 = x < 0 ? -x : 0, i1 = x + from->w < to->w ? from->w : to->w - x;
    for (int j = y < 0 ? -y : 0; j < from->h && y + j < to->h; j++) {
        unsigned *p = to->at + (y + j) * to->row + x, *q = from->at + j * from->row;
        for (int i = i0; i < i1; i++) p[i] = q[i];
    }
}

void pointer(const struct canvas *c, int x, int y) {
    static const unsigned char arrow[POINTER_H] = { 0x80, 0xC0, 0xE0, 0xF0, 0xF8, 0xFC, 0xFE, 0xF0, 0xD8, 0x98, 0x0C, 0x0C };
    for (int j = 0; j < POINTER_H; j++) {
        for (int i = 0; i < POINTER_W; i++) {
            if (arrow[j] & 0x80 >> i) fill(c, x + i, y + j, 1, 1, 0xFFFFFF);
        }
    }
}
