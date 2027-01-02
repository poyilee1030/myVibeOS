/* =============================================================================
 * ansi.h — 終端機的控制碼（Step 57）：kernel 的主控台（vga.c）與桌面上的終端機（user/term.c）用同一份
 * =============================================================================
 *  程式只會「寫 byte 到 fd 1」，想移動游標、清掉一行，也只能寫 byte。做法是 1970 年代終端機留下來的：
 *  ESC（27）開頭的一串不是要印的字，是命令。「ESC [ 數字 ; 數字 字母」，字母說做什麼：
 *      ESC [ 列 ; 行 H    游標移到那裡（從 1 數起；不寫就是 1）
 *      ESC [ K            從游標清到這一列的結尾
 *      ESC [ 2 J          清整個畫面，游標不動
 *      ESC [ 7 m          之後的字反白；ESC [ 0 m 或 ESC [ m 恢復
 *  照這個標準做，主機上的終端機接在序列埠的另一頭也看得懂。其他的命令收完就丟掉，不印出來。
 *
 *  一串可能分成好幾次 write 送來，所以收到一半的樣子要記在 struct ansi 裡。
 * ========================================================================== */
#ifndef ANSI_H
#define ANSI_H

#define ANSI_ROWS 25
#define ANSI_COLS 80

struct ansi {
    int state;                 /* 0 = 平常、1 = 剛收到 ESC、2 = 收到 ESC [ 了 */
    int n, p[3];               /* 正在收第幾個數字、收到的數字。更多個的時候，最後一個一直放在 p[2] */
    int row, col;              /* ANSI_MOVE：移到哪裡（從 0 數起，一定在畫面裡）*/
    int reverse;               /* 現在要不要反白 */
};

/* 收到一個 byte 之後，畫面要做什麼。PRINT：它是一般的字（或 \n 之類），照平常的做 */
enum { ANSI_PRINT, ANSI_NOTHING, ANSI_MOVE, ANSI_CLEAR_LINE, ANSI_CLEAR_ALL };

static inline int ansi_feed(struct ansi *a, char c) {
    if (c == 27) {                                       /* 收到一半又來一個 ESC：前面那一串不算，從這裡重新開始 */
        a->state = 1;
        a->n = a->p[0] = a->p[1] = a->p[2] = 0;
        return ANSI_NOTHING;
    }
    if (a->state == 0) return ANSI_PRINT;
    if (c >= 0 && c < ' ') {                             /* 一串的中間不會有換行：它壞了，這個 \n 還是要做 */
        a->state = 0;
        return ANSI_PRINT;
    }
    if (a->state == 1) {
        a->state = c == '[' ? 2 : 0;
        return ANSI_NOTHING;
    }
    if (c >= '0' && c <= '9') {
        int v = a->p[a->n] * 10 + c - '0';
        a->p[a->n] = v > 999 ? 999 : v;                  /* 再長的數字也不會溢位 */
        return ANSI_NOTHING;
    }
    if (c == ';') {
        if (a->n < 2) a->n++;
        a->p[a->n] = 0;
        return ANSI_NOTHING;
    }
    if (c >= 0 && c < '@') return ANSI_NOTHING;          /* 「?」之類：這一串還沒有完 */
    a->state = 0;
    switch (c) {
    case 'H':
        a->row = a->p[0] < 1 ? 0 : a->p[0] > ANSI_ROWS ? ANSI_ROWS - 1 : a->p[0] - 1;
        a->col = a->p[1] < 1 ? 0 : a->p[1] > ANSI_COLS ? ANSI_COLS - 1 : a->p[1] - 1;
        return ANSI_MOVE;
    case 'K': return a->p[0] == 0 ? ANSI_CLEAR_LINE : ANSI_NOTHING;
    case 'J': return a->p[0] == 2 ? ANSI_CLEAR_ALL : ANSI_NOTHING;
    case 'm':
        if (a->p[a->n] == 7) a->reverse = 1;
        if (a->p[a->n] == 0) a->reverse = 0;
        return ANSI_NOTHING;
    }
    return ANSI_NOTHING;
}

#endif /* ANSI_H */
