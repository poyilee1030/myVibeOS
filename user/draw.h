/* =============================================================================
 * draw.h — 在一塊像素上畫長方形與字（Step 52；user/draw.c）
 * =============================================================================
 *  畫布可以是顯示記憶體，也可以是一塊普通的記憶體：都是「一列一列的 32 位元數字」。顏色是 0xRRGGBB。
 *  畫到外面的部分不畫，所以座標可以是負的。
 * ========================================================================== */
#ifndef DRAW_H
#define DRAW_H

struct canvas {
    unsigned *at;                 /* 左上角那個像素 */
    int w, h;                     /* 幾個像素 */
    int row;                      /* 一列佔幾個像素，可能比 w 多 */
};

#define GLYPH_W 8
#define GLYPH_H 16
#define POINTER_W 8
#define POINTER_H 12

void fill(const struct canvas *c, int x, int y, int w, int h, unsigned color);
void copy(const struct canvas *to, int x, int y, const struct canvas *from);                                    /* 整塊抄過去，左上角放在 (x, y) */
void pointer(const struct canvas *c, int x, int y);                                                           /* 滑鼠游標，尖端在 (x, y) */
void text(const struct canvas *c, const unsigned char *font, int x, int y, const char *s, unsigned color);   /* 只畫筆畫，底色不動 */

#endif /* DRAW_H */
